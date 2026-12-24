// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_TPCD_HEURISTICS_REDIRECT_HEURISTIC_TAB_HELPER_H_
#define CONTENT_BROWSER_TPCD_HEURISTICS_REDIRECT_HEURISTIC_TAB_HELPER_H_

#include <optional>
#include <set>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "content/browser/btm/btm_bounce_detector.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

class GURL;

namespace content {

class BtmServiceImpl;
class WebContents;

class RedirectHeuristicTabHelper
    : public WebContentsObserver,
      public WebContentsUserData<RedirectHeuristicTabHelper>,
      public RedirectChainDetector::Observer {
 public:
  ~RedirectHeuristicTabHelper() override;

  CONTENT_EXPORT static std::set<std::string> AllSitesFollowingFirstParty(
      WebContents* web_contents,
      const GURL& first_party_url);

 private:
  explicit RedirectHeuristicTabHelper(WebContents* web_contents);
  // So WebContentsUserData::CreateForWebContents() can call the constructor.
  friend class WebContentsUserData<RedirectHeuristicTabHelper>;

  // Create all eligible RedirectHeuristic grants for the current redirect
  // chain. This may create a storage access grant for any site in the redirect
  // chain on the last committed site, if it meets the criteria.
  void CreateAllRedirectHeuristicGrants(const GURL& first_party_url);
  void CreateRedirectHeuristicGrant(const GURL& url,
                                    const GURL& first_party_url,
                                    base::TimeDelta grant_duration,
                                    bool has_interaction);

  // Start WebContentsObserver overrides:
  void WebContentsDestroyed() override;

  // Start RedirectChainDetector::Observer overrides:
  void OnNavigationCommitted(NavigationHandle* navigation_handle) override;

  raw_ptr<RedirectChainDetector> detector_;
  raw_ptr<BtmServiceImpl> dips_service_;

  base::ScopedObservation<RedirectChainDetector,
                          RedirectChainDetector::Observer>
      obs_{this};
  base::WeakPtrFactory<RedirectHeuristicTabHelper> weak_factory_{this};
  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace content

#endif  // CONTENT_BROWSER_TPCD_HEURISTICS_REDIRECT_HEURISTIC_TAB_HELPER_H_
