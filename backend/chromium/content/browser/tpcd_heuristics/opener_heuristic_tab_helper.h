// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_TPCD_HEURISTICS_OPENER_HEURISTIC_TAB_HELPER_H_
#define CONTENT_BROWSER_TPCD_HEURISTICS_OPENER_HEURISTIC_TAB_HELPER_H_

#include <memory>

#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace content {

// Observers a WebContents to detect pop-ups with user interaction, in order to
// grant storage access.
class OpenerHeuristicTabHelper
    : public WebContentsObserver,
      public WebContentsUserData<OpenerHeuristicTabHelper> {
 public:
  ~OpenerHeuristicTabHelper() override;

 private:
  // Observes a WebContents which *is* a pop-up with opener access, to detect
  // user interaction.
  class PopupObserver : public WebContentsObserver {
   public:
    PopupObserver(WebContents* web_contents, const url::Origin& opener_origin);
    ~PopupObserver() override;

   private:
    // Creates a storage access grant for the interaction.
    void CreateOpenerHeuristicGrant(const GURL& url);

    // WebContentsObserver overrides:
    void DidFinishNavigation(NavigationHandle* navigation_handle) override;
    void FrameReceivedUserActivation(
        RenderFrameHost* render_frame_host) override;
    void WebAuthnAssertionRequestSucceeded(
        RenderFrameHost* render_frame_host) override;
    void OnInteraction(RenderFrameHost* render_frame_host);

    // The origin of the page that opened the pop-up.
    const url::Origin opener_origin_;
    bool has_committed_ = false;
    bool interaction_seen_ = false;
  };

  // To allow use of WebContentsUserData::CreateForWebContents()
  friend class WebContentsUserData<OpenerHeuristicTabHelper>;

  explicit OpenerHeuristicTabHelper(WebContents* web_contents);

  // WebContentsObserver overrides:
  void DidOpenRequestedURL(WebContents* new_contents,
                           RenderFrameHost* source_render_frame_host,
                           const GURL& url,
                           const Referrer& referrer,
                           WindowOpenDisposition disposition,
                           ui::PageTransition transition,
                           bool started_from_context_menu,
                           bool renderer_initiated) override;

  // Populated only when the observed WebContents is a pop-up.
  std::unique_ptr<PopupObserver> popup_observer_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace content

#endif  // CONTENT_BROWSER_TPCD_HEURISTICS_OPENER_HEURISTIC_TAB_HELPER_H_
