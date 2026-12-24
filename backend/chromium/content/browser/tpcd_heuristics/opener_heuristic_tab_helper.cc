// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/tpcd_heuristics/opener_heuristic_tab_helper.h"

#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "components/content_settings/core/common/features.h"
#include "content/browser/btm/btm_service_impl.h"
#include "content/browser/btm/btm_utils.h"
#include "content/public/browser/content_browser_client.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/content_client.h"
#include "net/base/schemeful_site.h"

using content_settings::features::EnableForIframeTypes;

namespace content {

OpenerHeuristicTabHelper::OpenerHeuristicTabHelper(WebContents* web_contents)
    : WebContentsObserver(web_contents),
      WebContentsUserData<OpenerHeuristicTabHelper>(*web_contents) {}

OpenerHeuristicTabHelper::~OpenerHeuristicTabHelper() = default;

void OpenerHeuristicTabHelper::InitPopup(const GURL& popup_url,
                                         const url::Origin& opener_origin) {
  popup_observer_ =
      std::make_unique<PopupObserver>(web_contents(), popup_url, opener_origin);

  if (!content_settings::features::
           kTpcdWritePopupPastInteractionHeuristicsGrants.Get()
               .is_positive()) {
    // A past interaction gives no grant, so there is nothing to look up.
    return;
  }

  BtmServiceImpl* btm_service =
      BtmServiceImpl::Get(web_contents()->GetBrowserContext());
  if (!btm_service) {
    // If BTM is disabled, we can't look up past interaction.
    // TODO(rtarpine): consider falling back to SiteEngagementService.
    return;
  }

  btm_service->storage()
      ->AsyncCall(&BtmStorage::LastUserActivationOrAuthnAssertionTime)
      .WithArgs(popup_url)
      .Then(base::BindOnce(&OpenerHeuristicTabHelper::GotLastInteractionTime,
                           weak_factory_.GetWeakPtr()));
}

void OpenerHeuristicTabHelper::GotLastInteractionTime(
    std::optional<base::Time> last_interaction_time) {
  popup_observer_->SetHadPastInteraction(last_interaction_time.has_value());
}

void OpenerHeuristicTabHelper::DidOpenRequestedURL(
    WebContents* new_contents,
    RenderFrameHost* source_render_frame_host,
    const GURL& url,
    const Referrer& referrer,
    WindowOpenDisposition disposition,
    ui::PageTransition transition,
    bool started_from_context_menu,
    bool renderer_initiated) {
  if (source_render_frame_host->GetMainFrame() !=
      web_contents()->GetPrimaryMainFrame()) {
    // Not sure exactly when this happens, but it seems to involve devtools.
    // Cf. crbug.com/1448789
    return;
  }

  if (!PassesIframeInitiatorCheck(source_render_frame_host)) {
    return;
  }

  if (!new_contents->HasOpener()) {
    // Ignore if popup doesn't have opener access.
    return;
  }

  // Create an OpenerHeuristicTabHelper for the popup.
  //
  // Note: TabHelpers::AttachTabHelpers() creates OpenerHeuristicTabHelper, but
  // on Android that can happen after DidOpenRequestedURL() is called (on other
  // platforms it seems to happen first). So create it now if it doesn't already
  // exist.
  OpenerHeuristicTabHelper::CreateForWebContents(new_contents);
  OpenerHeuristicTabHelper::FromWebContents(new_contents)
      ->InitPopup(
          url, web_contents()->GetPrimaryMainFrame()->GetLastCommittedOrigin());
}

bool OpenerHeuristicTabHelper::PassesIframeInitiatorCheck(
    RenderFrameHost* source_render_frame_host) {
  if (source_render_frame_host->IsInPrimaryMainFrame()) {
    return true;
  }

  switch (
      content_settings::features::kTpcdPopupHeuristicEnableForIframeInitiator
          .Get()) {
    case EnableForIframeTypes::kNone:
      return false;
    case EnableForIframeTypes::kAll:
      return true;
    case EnableForIframeTypes::kFirstParty: {
      // Check that the frame tree consists of only first-party iframes.
      std::string main_frame_site = GetSiteForBtm(
          source_render_frame_host->GetMainFrame()->GetLastCommittedURL());
      RenderFrameHost* rfh_itr = source_render_frame_host;
      while (rfh_itr->GetParent() != nullptr) {
        if (GetSiteForBtm(rfh_itr->GetLastCommittedURL()) != main_frame_site) {
          return false;
        }
        rfh_itr = rfh_itr->GetParent();
      }
      return true;
    }
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(OpenerHeuristicTabHelper);

OpenerHeuristicTabHelper::PopupObserver::PopupObserver(
    WebContents* web_contents,
    const GURL& initial_url,
    const url::Origin& opener_origin)
    : WebContentsObserver(web_contents),
      initial_url_(initial_url),
      opener_origin_(opener_origin) {}

OpenerHeuristicTabHelper::PopupObserver::~PopupObserver() = default;

void OpenerHeuristicTabHelper::PopupObserver::SetHadPastInteraction(
    bool had_past_interaction) {
  CHECK(!had_past_interaction_.has_value())
      << "SetHadPastInteraction() called more than once";
  had_past_interaction_ = had_past_interaction;
  MaybeCreateGrantForPastInteraction();
}

void OpenerHeuristicTabHelper::PopupObserver::
    MaybeCreateGrantForPastInteraction() {
  if (!has_committed_ || !had_past_interaction_.value_or(false)) {
    return;
  }

  MaybeCreateOpenerHeuristicGrant(
      initial_url_,
      content_settings::features::kTpcdWritePopupPastInteractionHeuristicsGrants
          .Get());
}

void OpenerHeuristicTabHelper::PopupObserver::DidFinishNavigation(
    NavigationHandle* navigation_handle) {
  if (!navigation_handle->IsInPrimaryMainFrame() ||
      !navigation_handle->HasCommitted() ||
      navigation_handle->IsSameDocument()) {
    return;
  }

  // Only the first committed navigation in the new popup matters.
  if (has_committed_) {
    return;
  }

  has_committed_ = true;
  is_ad_tagged_ = navigation_handle->StartedWithTransientActivation() &&
                  navigation_handle->StartedByAd();
  MaybeCreateGrantForPastInteraction();
}

void OpenerHeuristicTabHelper::PopupObserver::FrameReceivedUserActivation(
    RenderFrameHost* render_frame_host) {
  OnInteraction(render_frame_host);
}

void OpenerHeuristicTabHelper::PopupObserver::WebAuthnAssertionRequestSucceeded(
    RenderFrameHost* render_frame_host) {
  OnInteraction(render_frame_host);
}

void OpenerHeuristicTabHelper::PopupObserver::OnInteraction(
    RenderFrameHost* render_frame_host) {
  if (!render_frame_host->IsInPrimaryMainFrame()) {
    return;
  }

  // Only the first interaction after the popup loaded its initial URL counts.
  if (interaction_seen_ || !has_committed_) {
    return;
  }
  interaction_seen_ = true;

  MaybeCreateOpenerHeuristicGrant(
      render_frame_host->GetLastCommittedURL(),
      content_settings::features::
          kTpcdWritePopupCurrentInteractionHeuristicsGrants.Get());
}

void OpenerHeuristicTabHelper::PopupObserver::MaybeCreateOpenerHeuristicGrant(
    const GURL& url,
    base::TimeDelta grant_duration) {
  if (!base::FeatureList::IsEnabled(
          content_settings::features::kTpcdHeuristicsGrants) ||
      !grant_duration.is_positive()) {
    return;
  }

  if (is_ad_tagged_ &&
      content_settings::features::kTpcdPopupHeuristicDisableForAdTaggedPopups
          .Get()) {
    return;
  }

  GetContentClient()->browser()->GrantCookieAccessDueToHeuristic(
      web_contents()->GetBrowserContext(), net::SchemefulSite(opener_origin_),
      net::SchemefulSite(url::Origin::Create(url)), grant_duration,
      /*ignore_schemes=*/false);
}

}  // namespace content
