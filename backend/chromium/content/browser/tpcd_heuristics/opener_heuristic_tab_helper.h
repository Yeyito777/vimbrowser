// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_TPCD_HEURISTICS_OPENER_HEURISTIC_TAB_HELPER_H_
#define CONTENT_BROWSER_TPCD_HEURISTICS_OPENER_HEURISTIC_TAB_HELPER_H_

#include <memory>
#include <optional>

#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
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
    PopupObserver(WebContents* web_contents,
                  const GURL& initial_url,
                  const url::Origin& opener_origin);
    ~PopupObserver() override;

    // Set whether the user interacted with this pop-up's site before.
    void SetHadPastInteraction(bool had_past_interaction);

   private:
    // Creates a storage access grant for a past interaction, if supported, once
    // the pop-up has committed and past interactions are known.
    void MaybeCreateGrantForPastInteraction();

    // Create a storage access grant, if eligible per experiment flags.
    void MaybeCreateOpenerHeuristicGrant(const GURL& url,
                                         base::TimeDelta grant_duration);

    // WebContentsObserver overrides:
    void DidFinishNavigation(NavigationHandle* navigation_handle) override;
    void FrameReceivedUserActivation(
        RenderFrameHost* render_frame_host) override;
    void WebAuthnAssertionRequestSucceeded(
        RenderFrameHost* render_frame_host) override;
    void OnInteraction(RenderFrameHost* render_frame_host);

    // The URL originally passed to window.open().
    const GURL initial_url_;
    // The origin of the page that opened the pop-up.
    const url::Origin opener_origin_;
    // Whether the user interacted with the site before the pop-up opened. Not
    // set until it was read from the BtmService.
    std::optional<bool> had_past_interaction_;
    bool has_committed_ = false;
    bool interaction_seen_ = false;

    // Whether the first committed navigation in this popup is ad-tagged. Used
    // for gating storage access grant creation (under a flag).
    bool is_ad_tagged_ = false;
  };

  // To allow use of WebContentsUserData::CreateForWebContents()
  friend class WebContentsUserData<OpenerHeuristicTabHelper>;

  explicit OpenerHeuristicTabHelper(WebContents* web_contents);

  // Called when the observed WebContents is a popup.
  void InitPopup(const GURL& popup_url, const url::Origin& opener_origin);
  // Asynchronous callback for reading the last interaction with the popup's
  // site from the BtmService.
  void GotLastInteractionTime(std::optional<base::Time> last_interaction_time);
  // Check whether `source_render_frame_host` is a valid popup initiator frame,
  // per the experiment flags.
  bool PassesIframeInitiatorCheck(RenderFrameHost* source_render_frame_host);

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
  base::WeakPtrFactory<OpenerHeuristicTabHelper> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace content

#endif  // CONTENT_BROWSER_TPCD_HEURISTICS_OPENER_HEURISTIC_TAB_HELPER_H_
