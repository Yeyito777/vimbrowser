// Copyright (c) 2012 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_BROWSER_INFO_H_
#define CEF_LIBCEF_BROWSER_BROWSER_INFO_H_
#pragma once

#include <vector>

#include "base/containers/flat_map.h"
#include "base/functional/callback.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "base/synchronization/lock.h"
#include "cef/include/internal/cef_ptr.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/render_frame_host.h"

class CefBrowserHostBase;
class CefFrameHostImpl;

// CefBrowserInfo is used to associate a browser ID and render view/process
// IDs with a particular CefBrowserHostBase. Render view/process IDs may change
// during the lifetime of a single CefBrowserHostBase.
//
// CefBrowserInfo objects are managed by CefBrowserInfoManager and should not be
// created directly.
class CefBrowserInfo : public base::RefCountedThreadSafe<CefBrowserInfo> {
 public:
  CefBrowserInfo(int browser_id, bool is_popup);

  CefBrowserInfo(const CefBrowserInfo&) = delete;
  CefBrowserInfo& operator=(const CefBrowserInfo&) = delete;

  int browser_id() const { return browser_id_; }
  bool is_popup() const { return is_popup_; }

  // May return nullptr if the browser has not yet been created (before
  // SetBrowser) or if the browser has been destroyed (after BrowserDestroyed).
  CefRefPtr<CefBrowserHostBase> browser() const;

  // Returns true if the browser has been created (after SetBrowser) and is not
  // yet closing (before SetClosing or WebContentsDestroyed).
  bool IsValid() const;

  // Returns true if the browser is closing (after SetClosing or
  // WebContentsDestroyed).
  bool IsClosing() const;

  // Called from CefBrowserHostBase constructor.
  void SetBrowser(CefRefPtr<CefBrowserHostBase> browser);

  // Called from CefBrowserHostBase::OnBeforeClose.
  void SetClosing();

  // Called from CefBrowserHostBase::DestroyWebContents.
  void WebContentsDestroyed();

  // Called from CefBrowserHostBase::DestroyBrowser.
  void BrowserDestroyed();

  // Ensure that a frame record exists for |host|. Called for the main frame
  // when the RenderView is created, or for a sub-frame when the associated
  // RenderFrame is created in the renderer process.
  // Called from CefBrowserContentsDelegate::RenderFrameCreated.
  void MaybeCreateFrame(content::RenderFrameHost* host);

  // Used to track state changes such as entering/exiting the BackForwardCache.
  // Called from CefBrowserContentsDelegate::RenderFrameHostStateChanged.
  void FrameHostStateChanged(
      content::RenderFrameHost* host,
      content::RenderFrameHost::LifecycleState old_state,
      content::RenderFrameHost::LifecycleState new_state);

  // Remove the frame record for |host|. Called for the main frame when the
  // RenderView is destroyed, or for a sub-frame when the associated RenderFrame
  // is destroyed in the renderer process.
  // Called from CefBrowserContentsDelegate::RenderFrameDeleted.
  void RemoveFrame(content::RenderFrameHost* host);

  // The current main frame remains a navigation target across renderer loss
  // until a new main frame takes its place.
  CefRefPtr<CefFrameHostImpl> GetMainFrame();

  // Creates a temporary sub-frame object for situations during navigation or
  // resource loading where a RFH does not yet exist. If |parent_frame_id|
  // is invalid the current main frame will be specified as the parent.
  // Temporary frame objects are not tracked but will be implicitly detached
  // on browser destruction.
  CefRefPtr<CefFrameHostImpl> CreateTempSubFrame(
      const content::GlobalRenderFrameHostId& parent_global_id);

  // Returns the frame object matching the specified host or nullptr if no match
  // is found. Must be called on the UI thread.
  CefRefPtr<CefFrameHostImpl> GetFrameForHost(
      const content::RenderFrameHost* host,
      bool prefer_speculative = false) const;

  // Returns the frame object matching the specified ID/token or nullptr if no
  // match is found. Safe to call from any thread.
  CefRefPtr<CefFrameHostImpl> GetFrameForGlobalId(
      const content::GlobalRenderFrameHostId& global_id,
      bool prefer_speculative = false) const;
  // An explicit token must only resolve to its own active document.
  CefRefPtr<CefFrameHostImpl> GetFrameForGlobalToken(
      const content::GlobalRenderFrameHostToken& global_token) const;

  using FrameHostList = std::vector<CefRefPtr<CefFrameHostImpl>>;
  FrameHostList GetAllFrames() const;
  size_t GetFrameCount() const;

  class NavigationLock final : public base::RefCounted<NavigationLock> {
   private:
    friend class CefBrowserInfo;
    friend class base::RefCounted<NavigationLock>;

    // All usage is via friend declaration. NOLINTNEXTLINE
    NavigationLock();
    // All usage is via friend declaration. NOLINTNEXTLINE
    ~NavigationLock();

    base::OnceClosure pending_action_;
    base::WeakPtrFactory<NavigationLock> weak_ptr_factory_;
  };

  // Block navigation actions on NavigationLock life span. Must be called on the
  // UI thread.
  scoped_refptr<NavigationLock> CreateNavigationLock();

  // Returns true if navigation actions are currently blocked. If this method
  // returns true the most recent |pending_action| will be executed on the UI
  // thread once the navigation lock is released. Must be called on the UI
  // thread.
  bool IsNavigationLocked(base::OnceClosure pending_action);

 private:
  friend class base::RefCountedThreadSafe<CefBrowserInfo>;

  ~CefBrowserInfo();

  enum class State { kPending, kActive, kInactive };
  struct FrameInfo {
    CefRefPtr<CefFrameHostImpl> frame;
    State state = State::kPending;
  };

  // Returns the displaced main frame. Release its Mojo pipe outside lock_:
  // a cancelled request can synchronously invoke the embedder's callback.
  CefRefPtr<CefFrameHostImpl> Activate(FrameInfo& info,
                                       content::RenderFrameHost* host);

  const int browser_id_;
  const bool is_popup_;

  // Navigation will be blocked while |navigation_lock_| exists.
  // Only accessed on the UI thread.
  base::WeakPtr<NavigationLock> navigation_lock_;

  mutable base::Lock lock_;

  // The below members must be protected by |lock_|.

  CefRefPtr<CefBrowserHostBase> browser_;

  // Most tabs have just one frame. Keep entries inline in the index and
  // never retain pointers to them across insertions or removals.
  base::flat_map<content::GlobalRenderFrameHostId, FrameInfo> frames_;
  base::flat_map<content::GlobalRenderFrameHostToken,
                 content::GlobalRenderFrameHostId> frame_ids_;

  // The current main frame.
  CefRefPtr<CefFrameHostImpl> main_frame_;

  // True if the browser is currently closing.
  bool is_closing_ = false;

};

#endif  // CEF_LIBCEF_BROWSER_BROWSER_INFO_H_
