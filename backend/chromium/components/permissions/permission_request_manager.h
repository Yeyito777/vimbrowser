// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PERMISSIONS_PERMISSION_REQUEST_MANAGER_H_
#define COMPONENTS_PERMISSIONS_PERMISSION_REQUEST_MANAGER_H_

#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/gtest_prod_util.h"
#include "base/memory/weak_ptr.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/permissions/permission_prompt.h"
#include "components/permissions/permission_request_queue.h"
#include "components/permissions/request_type.h"
#include "components/permissions/resolvers/permission_prompt_options.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

class GURL;

namespace content {
class RenderFrameHost;
}

namespace test {
class PermissionRequestManagerTestApi;
class MockPermissionRequestManager;
}  // namespace test

namespace permissions {
class PermissionRequest;
enum class PermissionAction;

// Provides access to permissions bubbles. Allows clients to add a request
// callback interface to the existing permission bubble configuration.
// Depending on the situation and policy, that may add new UI to an existing
// permission bubble, create and show a new permission bubble, or provide no
// visible UI action at all. (In that case, the request will be immediately
// informed that the permission request failed.)
//
// A PermissionRequestManager is associated with a particular WebContents.
// Requests attached to a particular WebContents' PBM must outlive it.
//
// The PermissionRequestManager should be addressed on the UI thread.
class PermissionRequestManager
    : public content::WebContentsObserver,
      public content::WebContentsUserData<PermissionRequestManager>,
      public PermissionPrompt::Delegate {
 public:
  ~PermissionRequestManager() override;

  // Takes ownership of a new request and adds it to the permission bubble. The
  // PermissionRequestManager will destroy the request after handling it.
  // If a bubble is visible when this call is made, the request will be queued
  // up and shown after the current bubble closes. A request with message text
  // identical to an outstanding request will be merged with the outstanding
  // request, and will have the same callbacks called as the outstanding
  // request.
  void AddRequest(content::RenderFrameHost* source_frame,
                  std::unique_ptr<PermissionRequest> request);

  bool IsRequestInProgress() const;

  // WebContentsObserver:
  void DidStartNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DocumentOnLoadCompletedInPrimaryMainFrame() override;
  void DOMContentLoaded(content::RenderFrameHost* render_frame_host) override;
  void WebContentsDestroyed() override;
  void OnVisibilityChanged(content::Visibility visibility) override;

  // PermissionPrompt::Delegate:
  const std::vector<std::unique_ptr<PermissionRequest>>& Requests() override;
  GURL GetRequestingOrigin() const override;
  GURL GetEmbeddingOrigin() const override;
  void Accept(const PromptOptions& prompt_options) override;
  void AcceptThisTime(const PromptOptions& prompt_options) override;
  void Deny(const PromptOptions& prompt_options) override;
  void Dismiss(const PromptOptions& prompt_options) override;
  void Ignore(const PromptOptions& prompt_options) override;

  // Returns true if there is a request in progress that is initiated by an
  // embedded permission element.
  bool IsCurrentRequestEmbeddedPermissionElementInitiated() const;

 private:
  friend class test::PermissionRequestManagerTestApi;
  friend class test::MockPermissionRequestManager;
  friend class content::WebContentsUserData<PermissionRequestManager>;
  FRIEND_TEST_ALL_PREFIXES(PermissionRequestManagerTest, WeakDuplicateRequests);
  FRIEND_TEST_ALL_PREFIXES(PermissionRequestManagerTest,
                           WeakDuplicateRequestsAccept);

  explicit PermissionRequestManager(content::WebContents* web_contents);

  struct lex_compare {
    bool operator()(const base::WeakPtr<PermissionRequest>& lhs,
                    const base::WeakPtr<PermissionRequest>& rhs) const {
      CHECK(lhs);
      CHECK(rhs);
      return lhs.get() < rhs.get();
    }
  };
  // Preempts the current requests if the pending requests queue has a more
  // important one.
  // Determine the next request candidate would be prompted later and push the
  // candidate to front of the pending queue.
  // Return true if we keep showing the current request, otherwise return false
  bool ReprioritizeCurrentRequestIfNeeded();

  // Returns true if the request's source frame can be found and is active.
  // This means, its render frame host is committed and lives inside a page
  // presented to the user, i.e. its not a prerendered or back-forward cached
  // page. Side effect: In the case of the RenderFrameHost is inactive, this
  // ensures it will be never activated through the following:
  //
  // - For BackForwardCache: it evicts the document from the cache and
  //   triggers deletion.
  // - For Prerendering: it cancels prerendering and triggers deletion.
  //
  //  For more information see
  //  RenderFrameHost::IsInactiveAndDisallowActivation()

  bool HasActiveSourceFrameOrDisallowActivationOtherwise(
      PermissionRequest* request) const;

  // Cancels a request and removes it from |request_sources_map_| and
  // |validated_requests_|.
  void FinalizeAndCancelRequest(PermissionRequest* request);

  // Adds `request` into `pending_permission_requests_`, and request's
  // `source_frame` into `request_sources_map_`.
  void QueueRequest(content::RenderFrameHost* source_frame,
                    std::unique_ptr<PermissionRequest> request);

  // Returns the current requests to pending_permission_requests_ to process
  // them after the new requests.
  void PreemptAndRequeueCurrentRequest();

  // If a request isn't already in progress, dequeue and show the request
  // prompt.
  void DequeueRequestIfNeeded();

  // Schedule a call to |DequeueRequestIfNeeded|. Is needed to ensure requests
  // that can be grouped together have time to all be added to the queue.
  void ScheduleDequeueRequestIfNeeded();

  // Shows the prompt for a request that has just been dequeued, or re-show a
  // prompt after switching tabs away and back.
  void ShowPrompt();

  // Delete the view object
  void DeletePrompt();

  // Finalize request.
  void ResetViewStateForCurrentRequest();

  // Informs the autoblocker about the requests being decided and finalizes
  // them.
  void CurrentRequestsDecided(PermissionAction permission_action);
  void FinalizeCurrentRequests();

  // Cancel all pending or active requests and destroy the PermissionPrompt if
  // one exists. This is called if the WebContents is destroyed or navigates its
  // main frame.
  void CleanUpRequests();

  // Searches |requests_| and |pending_permission_requests_| - but *not*
  // |duplicate_requests_| - for a request matching |request|, and returns the
  // matching request, or |nullptr| if no match. Note that the matching request
  // may or may not be the same object as |request|.
  PermissionRequest* GetExistingRequest(PermissionRequest* request) const;

  // Returns an iterator into |duplicate_requests_|, points the matching list,
  // or duplicate_requests_.end() if no match. The matching list contains all
  // the weak requests which are duplicate of the given |request| (see
  // |IsDuplicateOf|)
  using PermissionRequestList =
      std::list<std::list<std::unique_ptr<PermissionRequest>>>;
  PermissionRequestList::iterator FindDuplicateRequestList(
      PermissionRequest* request);

  // Trigger |visitor| for each live weak request which matches the given
  // request (see |IsDuplicateOf|) in the |duplicate_requests_|. Returns an
  // iterator into |duplicate_requests_|, points the matching list, or
  // duplicate_requests_.end() if no match.
  using DuplicateRequestVisitor =
      base::RepeatingCallback<void(const std::unique_ptr<PermissionRequest>&)>;
  PermissionRequestList::iterator VisitDuplicateRequests(
      DuplicateRequestVisitor visitor,
      PermissionRequest* request);

  // Calls PermissionGranted on a request and all its duplicates.
  void PermissionGrantedIncludingDuplicates(PermissionRequest* request,
                                            const PromptOptions& prompt_options,
                                            bool is_one_time);
  // Calls PermissionDenied on a request and all its duplicates.
  void PermissionDeniedIncludingDuplicates(PermissionRequest* request);
  // Calls Cancelled on a request and all its duplicates.
  void CancelRequestIncludingDuplicates(PermissionRequest* request);
  // Erases a request and all its duplicates.
  void FinishRequestIncludingDuplicates(PermissionRequest* request);

  // Returns true if there is a request in progress that is for exclusive
  // access.
  bool IsCurrentRequestExclusiveAccess() const;

  // Counts a dismissed or ignored request towards an embargo of its origin.
  void RecordActionForEmbargo(PermissionRequest* request,
                              PermissionAction permission_action);

  void RegisterTabSubscriptions(tabs::TabInterface* tab_interface);
  void OnTabActiveStatusChanged(bool is_active,
                                tabs::TabInterface* tab_interface);
  void OnTabDetached(tabs::TabInterface* tab_interface,
                     tabs::TabInterface::DetachReason reason);
  void OnTabAttached(tabs::TabInterface* tab_interface);
  void OnTabActiveChanged();

  // The UI surface for an active permission prompt if we're displaying one.
  // It stays alive when the user switches tabs.
  std::unique_ptr<PermissionPrompt> view_;

  // We only show new prompts when |tab_is_active_| is true.
  bool tab_is_active_;

  // Holds subscriptions for TabInterface active and visible callbacks.
  std::vector<base::CallbackListSubscription> tab_subscriptions_;
  // Holds subscriptions for TabInterface attach and detach callbacks.
  base::CallbackListSubscription tab_insert_subscription_;

  // The request (or requests) that the user is currently being prompted for.
  // When this is non-empty, the |view_| is generally non-null as long as the
  // tab is visible.
  std::vector<std::unique_ptr<PermissionRequest>> requests_;

  struct PermissionRequestSource {
    content::GlobalRenderFrameHostId requesting_frame_id;

    bool IsSourceFrameInactiveAndDisallowActivation() const;
  };

  PermissionRequestQueue pending_permission_requests_;

  // Stores the unique pointers of duplicated requests in a 2D list.
  PermissionRequestList duplicate_requests_;

  // Maps each PermissionRequest currently in |requests_| or
  // |pending_permission_requests_| to which RenderFrameHost it originated from.
  // Note that no date is stored for |duplicate_requests_|.
  std::map<PermissionRequest*, PermissionRequestSource> request_sources_map_;

  // Sequence of requests from pending queue will be marked as validated, when
  // we are extracting a group of requests from the queue to show to user. This
  // is an immature solution to avoid an infinitive loop of preempting, we would
  // not prempt a request if the incoming request is already validated.
  std::vector<base::WeakPtr<PermissionRequest>> validated_requests_;

  // Suppress notification permission prompts in this tab, regardless of the
  // origin requesting the permission.
  bool is_notification_prompt_cooldown_active_ = false;

  // True while the prompt is being destroyed. Callbacks from the prompt itself
  // should be ignored then.
  bool ignore_callbacks_from_prompt_ = false;

  // Whether the current request can be preempted or not. This is set when
  // callbacks are being issued to prevent potential re-entrant behavior of
  // those callbacks requesting a permission that would preempt the current one
  // and thus invalidate the iterator being used to issue the callback.
  bool can_preempt_current_request_ = true;

  base::WeakPtrFactory<PermissionRequestManager> weak_factory_{this};
  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace permissions

#endif  // COMPONENTS_PERMISSIONS_PERMISSION_REQUEST_MANAGER_H_
