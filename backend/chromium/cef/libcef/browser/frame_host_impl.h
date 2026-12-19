// Copyright (c) 2012 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_FRAME_HOST_IMPL_H_
#define CEF_LIBCEF_BROWSER_FRAME_HOST_IMPL_H_
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "base/synchronization/lock.h"
#include "cef/include/cef_frame.h"
#include "cef/libcef/common/mojom/cef.mojom.h"
#include "content/public/browser/global_routing_id.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "ui/base/page_transition_types.h"

namespace content {
class RenderFrameHost;
struct Referrer;
}  // namespace content

class GURL;

class CefBrowserInfo;
class CefBrowserHostBase;

// Implementation of CefFrame. CefFrameHostImpl objects should always be created
// or retrieved via CefBrowerInfo.
class CefFrameHostImpl : public CefFrame {
 public:
  // Create a temporary sub-frame.
  CefFrameHostImpl(
      scoped_refptr<CefBrowserInfo> browser_info,
      std::optional<content::GlobalRenderFrameHostToken> parent_frame_token);

  // Create a frame backed by a RFH and owned by CefBrowserInfo.
  CefFrameHostImpl(scoped_refptr<CefBrowserInfo> browser_info,
                   content::RenderFrameHost* render_frame_host);

  CefFrameHostImpl(const CefFrameHostImpl&) = delete;
  CefFrameHostImpl& operator=(const CefFrameHostImpl&) = delete;

  ~CefFrameHostImpl() override;

  // CefFrame methods
  bool IsValid() override;
  void Undo() override;
  void Redo() override;
  void Cut() override;
  void Copy() override;
  void Paste() override;
  void PasteAndMatchStyle() override;
  void Delete() override;
  void SelectAll() override;
  void ViewSource() override;
  void GetSource(CefRefPtr<CefStringVisitor> visitor) override;
  void GetText(CefRefPtr<CefStringVisitor> visitor) override;
  void LoadRequest(CefRefPtr<CefRequest> request) override;
  void LoadURL(const CefString& url) override;
  void ExecuteJavaScript(const CefString& jsCode,
                         const CefString& scriptUrl,
                         int startLine) override;
  bool IsMain() override;
  bool IsFocused() override;
  CefString GetName() override;
  CefString GetIdentifier() override;
  CefRefPtr<CefFrame> GetParent() override;
  CefString GetURL() override;
  CefRefPtr<CefBrowser> GetBrowser() override;
  CefRefPtr<CefURLRequest> CreateURLRequest(
      CefRefPtr<CefRequest> request,
      CefRefPtr<CefURLRequestClient> client) override;
  void SetFocused(bool focused);
  void RefreshAttributes();

  // Notification that a move or resize of the renderer's containing window has
  // started. Used on Windows and Linux with Alloy style.
  void NotifyMoveOrResizeStarted();

  // Load the specified request.
  void LoadRequest(cef::mojom::RequestParamsPtr params);

  // Load the specified URL.
  void LoadURLWithExtras(const std::string& url,
                         const content::Referrer& referrer,
                         ui::PageTransition transition,
                         const std::string& extra_headers);

  void ReadDocument(cef::mojom::DocumentFormat format,
                    cef::mojom::RenderFrame::ReadDocumentCallback callback);

  void EvaluateForVimbrowser(
      const blink::DocumentToken& document,
      base::TimeTicks deadline,
      std::string source,
      cef::mojom::RenderFrame::EvaluateForVimbrowserCallback callback);

  // Send JavaScript to the renderer for execution.
  void SendJavaScript(const std::u16string& jsCode,
                      const std::string& scriptUrl,
                      int startLine);

  // Returns the RFH currently associated with this frame. May return nullptr if
  // this frame is currenly detached. Do not directly compare RFH pointers; use
  // IsSameFrame() instead. Must be called on the UI thread.
  content::RenderFrameHost* GetRenderFrameHost() const;

  // Returns true if this frame and |frame_host| represent the same frame.
  // Frames are considered the same if they share the same frame token value,
  // so this method is safe to call even for detached frames. Must be called on
  // the UI thread.
  bool IsSameFrame(content::RenderFrameHost* frame_host) const;

  // Returns true if this frame is currently detached (e.g. no associated RFH).
  // Must be called on the UI thread.
  bool IsDetached() const;

  enum class DetachReason {
    RENDER_FRAME_DELETED,
    NEW_MAIN_FRAME,
    BROWSER_DESTROYED,
  };

  // Owned frame objects will be detached explicitly when the associated
  // RenderFrame is deleted. Temporary frame objects will be detached
  // implicitly via CefBrowserInfo::browser() returning nullptr. If
  // |is_current_main_frame| is true then only the RenderFrameHost references
  // will be released as we want the frame object itself to remain valid.
  // Returns (bool, bool) to indicate if frame detached and/or frame destroyed
  // notifications should be triggered respectively.
  std::pair<bool, bool> Detach(DetachReason reason, bool is_current_main_frame);

  // A new frame was created or a frame has swapped to active status from
  // prerendering or the back-forward cache. Update internal state if the RFH
  // has changed. See https://crbug.com/1179502#c8 for additional background.
  void MaybeAttach(scoped_refptr<CefBrowserInfo> browser_info,
                   content::RenderFrameHost* render_frame_host);

  bool is_temporary() const { return !frame_token_.has_value(); }
  std::optional<content::GlobalRenderFrameHostToken> frame_token() const {
    return frame_token_;
  }

  // PageTransition type for explicit navigations. This must pass the check in
  // ContentBrowserClient::IsExplicitNavigation for debug URLs (HandleDebugURL)
  // to work as expected.
  static const ui::PageTransition kPageTransitionExplicit;

 private:
  scoped_refptr<CefBrowserInfo> GetBrowserInfo() const;
  CefRefPtr<CefBrowserHostBase> GetBrowserHostBase() const;

  // The associated pipe is only opened for a frame the shell addresses.
  using RenderFrameType = mojo::AssociatedRemote<cef::mojom::RenderFrame>;
  using RenderFrameAction = base::OnceCallback<void(const RenderFrameType&)>;
  void SendToRenderFrame(const std::string& function_name,
                         RenderFrameAction action);

  std::string GetDebugString() const;

  const bool is_main_frame_;
  const std::optional<content::GlobalRenderFrameHostToken> frame_token_;

  // The following members are only modified on the UI thread but may be read
  // from any thread. Any modification on the UI thread, or any access from
  // non-UI threads, must be protected by |state_lock_|.
  mutable base::Lock state_lock_;
  scoped_refptr<CefBrowserInfo> browser_info_;
  bool is_focused_;
  CefString url_;
  CefString name_;
  std::optional<content::GlobalRenderFrameHostToken> parent_frame_token_;

  // The following members are only accessed on the UI thread.
  raw_ptr<content::RenderFrameHost> render_frame_host_ = nullptr;

  RenderFrameType render_frame_;

  IMPLEMENT_REFCOUNTING(CefFrameHostImpl);
};

#endif  // CEF_LIBCEF_BROWSER_FRAME_HOST_IMPL_H_
