// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/tpcd_heuristics/redirect_heuristic_tab_helper.h"

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "components/content_settings/core/common/features.h"
#include "content/browser/btm/btm_service_impl.h"
#include "content/browser/tpcd_heuristics/opener_heuristic_utils.h"
#include "content/common/features.h"
#include "content/public/browser/content_browser_client.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/common/content_client.h"

namespace content {

WEB_CONTENTS_USER_DATA_KEY_IMPL(RedirectHeuristicTabHelper);

RedirectHeuristicTabHelper::RedirectHeuristicTabHelper(
    WebContents* web_contents)
    : WebContentsObserver(web_contents),
      WebContentsUserData<RedirectHeuristicTabHelper>(*web_contents),
      detector_(RedirectChainDetector::FromWebContents(web_contents)),
      dips_service_(BtmServiceImpl::Get(web_contents->GetBrowserContext())) {
  obs_.Observe(detector_);
}

RedirectHeuristicTabHelper::~RedirectHeuristicTabHelper() = default;

void RedirectHeuristicTabHelper::OnNavigationCommitted(
    NavigationHandle* navigation_handle) {
  // Use the redirects just added to the BtmRedirectContext in order to
  // create new storage access grants when the Redirect heuristic applies.
  CreateAllRedirectHeuristicGrants(web_contents()->GetLastCommittedURL());
}

void RedirectHeuristicTabHelper::CreateAllRedirectHeuristicGrants(
    const GURL& first_party_url) {

  base::TimeDelta grant_duration =
      content_settings::features::kTpcdWriteRedirectHeuristicGrants.Get();
  if (!base::FeatureList::IsEnabled(
          content_settings::features::kTpcdHeuristicsGrants) ||
      !grant_duration.is_positive()) {
    return;
  }

  std::optional<std::set<std::string>> sites_with_aba_flow = std::nullopt;
  if (content_settings::features::kTpcdRedirectHeuristicRequireABAFlow.Get()) {
    sites_with_aba_flow =
        AllSitesFollowingFirstParty(web_contents(), first_party_url);
  }

  std::map<std::string, std::pair<GURL, bool>>
      sites_to_url_and_current_interaction = GetRedirectHeuristicURLs(
          detector_->CommittedRedirectContext(), first_party_url,
          sites_with_aba_flow,
          content_settings::features::
              kTpcdRedirectHeuristicRequireCurrentInteraction.Get());

  for (const auto& kv : sites_to_url_and_current_interaction) {
    auto [url, is_current_interaction] = kv.second;
    // If there was a current interaction, there is no need to call BtmStorage
    // to check the db for a past interaction.
    if (is_current_interaction) {
      CreateRedirectHeuristicGrant(url, first_party_url, grant_duration,
                                   /*has_interaction=*/true);
    } else {
      // If `kTpcdRedirectHeuristicRequireCurrentInteraction` is true, then
      // `GetRedirectHeuristicURLs` should not return any entries without a
      // current interaction.
      DCHECK(!content_settings::features::
                  kTpcdRedirectHeuristicRequireCurrentInteraction.Get());
      base::OnceCallback<void(std::optional<base::Time>)> create_grant =
          base::BindOnce(
              [](std::optional<base::Time> last_user_interaction_time) {
                return last_user_interaction_time.has_value();
              })
              .Then(base::BindOnce(
                  &RedirectHeuristicTabHelper::CreateRedirectHeuristicGrant,
                  weak_factory_.GetWeakPtr(), url, first_party_url,
                  grant_duration));

      CHECK(dips_service_);
      CHECK(!dips_service_->storage()->is_null());
      dips_service_->storage()
          ->AsyncCall(&BtmStorage::LastUserActivationOrAuthnAssertionTime)
          .WithArgs(url)
          .Then(std::move(create_grant));
    }
  }
}

void RedirectHeuristicTabHelper::CreateRedirectHeuristicGrant(
    const GURL& url,
    const GURL& first_party_url,
    base::TimeDelta grant_duration,
    bool has_interaction) {
  if (has_interaction) {
    // TODO(crbug.com/40282235): Make these grants lossy to avoid spamming
    // profile prefs with blocking requests.
    // TODO(crbug.com/40282235): Add bounds to these grants to avoid overflow.
    // TODO(crbug.com/40282235): Consider applying these grants only to rSA
    // calls.
    GetContentClient()->browser()->GrantCookieAccessDueToHeuristic(
        web_contents()->GetBrowserContext(),
        net::SchemefulSite(first_party_url), net::SchemefulSite(url),
        grant_duration, /*ignore_schemes=*/false);
  }
}

/* static */
std::set<std::string> RedirectHeuristicTabHelper::AllSitesFollowingFirstParty(
    WebContents* web_contents,
    const GURL& first_party_url) {
  std::set<std::string> sites;

  NavigationController& nav_controller = web_contents->GetController();
  const std::string first_party_site = GetSiteForBtm(first_party_url);

  int min_index = std::max(0, nav_controller.GetCurrentEntryIndex() -
                                  kAllSitesFollowingFirstPartyLookbackLength);
  std::optional<std::string> prev_site = std::nullopt;
  for (int ind = nav_controller.GetCurrentEntryIndex(); ind >= min_index;
       ind--) {
    std::string cur_site =
        GetSiteForBtm(nav_controller.GetEntryAtIndex(ind)->GetURL());

    if (cur_site == first_party_site) {
      if (prev_site.has_value() && *prev_site != first_party_site) {
        sites.insert(*prev_site);
      }
    }

    prev_site = cur_site;
  }

  return sites;
}

void RedirectHeuristicTabHelper::WebContentsDestroyed() {
  detector_ = nullptr;  // was observing the same WebContents.
  obs_.Reset();
}

}  // namespace content
