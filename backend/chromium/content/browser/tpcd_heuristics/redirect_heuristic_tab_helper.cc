// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/tpcd_heuristics/redirect_heuristic_tab_helper.h"

#include <map>

#include "base/time/time.h"
#include "content/public/browser/content_browser_client.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/common/content_client.h"
#include "net/base/schemeful_site.h"
#include "url/gurl.h"

namespace content {

WEB_CONTENTS_USER_DATA_KEY_IMPL(RedirectHeuristicTabHelper);

RedirectHeuristicTabHelper::RedirectHeuristicTabHelper(
    WebContents* web_contents)
    : WebContentsObserver(web_contents),
      WebContentsUserData<RedirectHeuristicTabHelper>(*web_contents),
      detector_(RedirectChainDetector::FromWebContents(web_contents)) {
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
  const BtmRedirectContext& redirects = detector_->CommittedRedirectContext();
  if (redirects.size() == 0) {
    return;
  }

  // Only sites that the user interacted with in this redirect chain, and that
  // followed the first party in the tab history (an A-B-A flow), get a grant.
  const std::set<std::string> sites_with_aba_flow =
      AllSitesFollowingFirstParty(web_contents(), first_party_url);
  const std::set<std::string> sites_with_current_interaction =
      redirects.AllSitesWithUserActivationOrAuthn();
  const std::string first_party_site = GetSiteForBtm(first_party_url);

  std::map<std::string, GURL> urls_by_site;
  for (size_t i = 0; i < redirects.size(); ++i) {
    const BtmRedirect& redirect = redirects[i];
    // The redirect heuristic does not apply for first-party cookie access.
    if (redirect.site != first_party_site &&
        sites_with_aba_flow.contains(redirect.site) &&
        sites_with_current_interaction.contains(redirect.site)) {
      // The first URL of a site in the chain wins, unless it is empty.
      GURL& url = urls_by_site[redirect.site];
      if (url.is_empty()) {
        url = redirect.redirector_url;
      }
    }
  }

  // TODO(crbug.com/40282235): Make these grants lossy to avoid spamming
  // profile prefs with blocking requests.
  // TODO(crbug.com/40282235): Add bounds to these grants to avoid overflow.
  // TODO(crbug.com/40282235): Consider applying these grants only to rSA
  // calls.
  for (const auto& [site, url] : urls_by_site) {
    GetContentClient()->browser()->GrantCookieAccessDueToHeuristic(
        web_contents()->GetBrowserContext(),
        net::SchemefulSite(first_party_url), net::SchemefulSite(url),
        base::Minutes(15), /*ignore_schemes=*/false);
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
