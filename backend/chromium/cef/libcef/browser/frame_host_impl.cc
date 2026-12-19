// Copyright (c) 2012 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#include "cef/libcef/browser/frame_host_impl.h"

#include "cef/include/cef_request.h"
#include "cef/include/cef_stream.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/net_service/browser_urlrequest_impl.h"
#include "cef/libcef/common/frame_util.h"
#include "cef/libcef/common/net/url_util.h"
#include "cef/libcef/common/request_impl.h"
#include "cef/libcef/common/string_util.h"
#include "cef/libcef/common/task_runner_impl.h"
#include "content/browser/renderer_host/frame_tree_node.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"

namespace {

void StringVisitCallback(CefRefPtr<CefStringVisitor> visitor,
                         base::ReadOnlySharedMemoryRegion response) {
  string_util::ExecuteWithScopedCefString(
      std::move(response),
      base::BindOnce([](CefRefPtr<CefStringVisitor> visitor,
                        const CefString& str) { visitor->Visit(str); },
                     visitor));
}

void ViewTextCallback(CefRefPtr<CefFrameHostImpl> frame,
                      base::ReadOnlySharedMemoryRegion response) {
  if (auto browser = frame->GetBrowser()) {
    string_util::ExecuteWithScopedCefString(
        std::move(response),
        base::BindOnce(
            [](CefRefPtr<CefBrowser> browser, const CefString& str) {
              CefBrowserHostBase::FromBrowser(browser)->ViewText(str);
            },
            browser));
  }
}

using CefFrameHostImplCommand = void (CefFrameHostImpl::*)();
using WebContentsCommand = void (content::WebContents::*)();

void ExecWebContentsCommand(CefFrameHostImpl* fh,
                            CefFrameHostImplCommand fh_func,
                            WebContentsCommand wc_func) {
  if (!CEF_CURRENTLY_ON_UIT()) {
    CEF_POST_TASK(CEF_UIT, base::BindOnce(fh_func, fh));
    return;
  }
  auto rfh = fh->GetRenderFrameHost();
  if (rfh) {
    auto web_contents = content::WebContents::FromRenderFrameHost(rfh);
    if (web_contents) {
      std::invoke(wc_func, web_contents);
      return;
    }
  }
}

#define EXEC_WEBCONTENTS_COMMAND(name)                  \
  ExecWebContentsCommand(this, &CefFrameHostImpl::name, \
                         &content::WebContents::name);

}  // namespace

CefFrameHostImpl::CefFrameHostImpl(
    scoped_refptr<CefBrowserInfo> browser_info,
    std::optional<content::GlobalRenderFrameHostToken> parent_frame_token)
    : is_main_frame_(false),
      browser_info_(browser_info),
      is_focused_(is_main_frame_),  // The main frame always starts focused.
      parent_frame_token_(std::move(parent_frame_token)) {
#if DCHECK_IS_ON()
  DCHECK(browser_info_);
  DCHECK_EQ(is_main_frame_, !parent_frame_token_.has_value());
#endif
}

CefFrameHostImpl::CefFrameHostImpl(scoped_refptr<CefBrowserInfo> browser_info,
                                   content::RenderFrameHost* render_frame_host)
    : is_main_frame_(render_frame_host->GetParent() == nullptr),
      frame_token_(render_frame_host->GetGlobalFrameToken()),
      browser_info_(browser_info),
      is_focused_(is_main_frame_),  // The main frame always starts focused.
      url_(render_frame_host->GetLastCommittedURL().spec()),
      name_(render_frame_host->GetFrameName()),
      parent_frame_token_(
          is_main_frame_
              ? std::optional<content::GlobalRenderFrameHostToken>()
              : render_frame_host->GetParent()->GetGlobalFrameToken()),
      render_frame_host_(render_frame_host) {
  DCHECK(browser_info_);
  DVLOG(1) << __func__ << ": " << GetDebugString() << " created ";
}

CefFrameHostImpl::~CefFrameHostImpl() {
  // Should have been Detached if not temporary.
  DCHECK(is_temporary() || !browser_info_);
  DCHECK(!render_frame_host_);
}

bool CefFrameHostImpl::IsValid() {
  return !!GetBrowserHostBase();
}

void CefFrameHostImpl::Undo() {
  EXEC_WEBCONTENTS_COMMAND(Undo);
}

void CefFrameHostImpl::Redo() {
  EXEC_WEBCONTENTS_COMMAND(Redo);
}

void CefFrameHostImpl::Cut() {
  EXEC_WEBCONTENTS_COMMAND(Cut);
}

void CefFrameHostImpl::Copy() {
  EXEC_WEBCONTENTS_COMMAND(Copy);
}

void CefFrameHostImpl::Paste() {
  EXEC_WEBCONTENTS_COMMAND(Paste);
}

void CefFrameHostImpl::PasteAndMatchStyle() {
  EXEC_WEBCONTENTS_COMMAND(PasteAndMatchStyle);
}

void CefFrameHostImpl::Delete() {
  EXEC_WEBCONTENTS_COMMAND(Delete);
}

void CefFrameHostImpl::SelectAll() {
  EXEC_WEBCONTENTS_COMMAND(SelectAll);
}

void CefFrameHostImpl::ViewSource() {
  ReadDocument(
      cef::mojom::DocumentFormat::kMarkup,
      base::BindOnce(&ViewTextCallback, CefRefPtr<CefFrameHostImpl>(this)));
}

void CefFrameHostImpl::GetSource(CefRefPtr<CefStringVisitor> visitor) {
  ReadDocument(cef::mojom::DocumentFormat::kMarkup,
               base::BindOnce(&StringVisitCallback, visitor));
}

void CefFrameHostImpl::GetText(CefRefPtr<CefStringVisitor> visitor) {
  ReadDocument(cef::mojom::DocumentFormat::kText,
               base::BindOnce(&StringVisitCallback, visitor));
}

void CefFrameHostImpl::LoadRequest(CefRefPtr<CefRequest> request) {
  auto params = cef::mojom::RequestParams::New();
  static_cast<CefRequestImpl*>(request.get())->Get(params);
  LoadRequest(std::move(params));
}

void CefFrameHostImpl::LoadURL(const CefString& url) {
  LoadURLWithExtras(url, content::Referrer(), kPageTransitionExplicit,
                    std::string());
}

void CefFrameHostImpl::ExecuteJavaScript(const CefString& jsCode,
                                         const CefString& scriptUrl,
                                         int startLine) {
  SendJavaScript(jsCode, scriptUrl, startLine);
}

bool CefFrameHostImpl::IsMain() {
  return is_main_frame_;
}

bool CefFrameHostImpl::IsFocused() {
  base::AutoLock lock_scope(state_lock_);
  return is_focused_;
}

CefString CefFrameHostImpl::GetName() {
  base::AutoLock lock_scope(state_lock_);
  return name_;
}

CefString CefFrameHostImpl::GetIdentifier() {
  if (!frame_token_) {
    return CefString();
  }
  return frame_util::MakeFrameIdentifier(*frame_token_);
}

CefRefPtr<CefFrame> CefFrameHostImpl::GetParent() {
  if (is_main_frame_) {
    return nullptr;
  }

  content::GlobalRenderFrameHostToken parent_frame_token;

  {
    base::AutoLock lock_scope(state_lock_);
    if (!parent_frame_token_) {
      return nullptr;
    }
    parent_frame_token = *parent_frame_token_;
  }

  if (auto browser = GetBrowserHostBase()) {
    return browser->GetFrameForGlobalToken(parent_frame_token);
  }

  return nullptr;
}

CefString CefFrameHostImpl::GetURL() {
  base::AutoLock lock_scope(state_lock_);
  return url_;
}

CefRefPtr<CefBrowser> CefFrameHostImpl::GetBrowser() {
  return GetBrowserHostBase().get();
}

CefRefPtr<CefURLRequest> CefFrameHostImpl::CreateURLRequest(
    CefRefPtr<CefRequest> request,
    CefRefPtr<CefURLRequestClient> client) {
  if (!request || !client) {
    return nullptr;
  }

  if (!CefTaskRunnerImpl::GetCurrentTaskRunner()) {
    DCHECK(false) << "called on invalid thread";
    return nullptr;
  }

  auto browser = GetBrowserHostBase();
  if (!browser) {
    return nullptr;
  }

  auto request_context = browser->request_context();

  CefRefPtr<CefBrowserURLRequest> impl =
      new CefBrowserURLRequest(this, request, client, request_context);
  if (impl->Start()) {
    return impl.get();
  }
  return nullptr;
}

void CefFrameHostImpl::SetFocused(bool focused) {
  CEF_REQUIRE_UIT();
  base::AutoLock lock_scope(state_lock_);
  is_focused_ = focused;
}

void CefFrameHostImpl::RefreshAttributes() {
  CEF_REQUIRE_UIT();

  base::AutoLock lock_scope(state_lock_);
  if (!render_frame_host_) {
    return;
  }
  url_ = render_frame_host_->GetLastCommittedURL().spec();

  // Use the assigned name if it is non-empty. This represents the name property
  // on the frame DOM element. If the assigned name is empty, revert to the
  // internal unique name. This matches the logic in render_frame_util::GetName.
  name_ = render_frame_host_->GetFrameName();
  if (name_.empty()) {
    const auto node = content::FrameTreeNode::GloballyFindByID(
        render_frame_host_->GetFrameTreeNodeId());
    if (node) {
      name_ = node->unique_name();
    }
  }

  if (!is_main_frame_) {
    parent_frame_token_ =
        render_frame_host_->GetParent()->GetGlobalFrameToken();
  }
}

void CefFrameHostImpl::NotifyMoveOrResizeStarted() {
  SendToRenderFrame(__FUNCTION__,
                    base::BindOnce([](const RenderFrameType& render_frame) {
                      render_frame->MoveOrResizeStarted();
                    }));
}

void CefFrameHostImpl::LoadRequest(cef::mojom::RequestParamsPtr params) {
  if (!url_util::FixupGURL(params->url)) {
    return;
  }

  SendToRenderFrame(__FUNCTION__,
                    base::BindOnce(
                        [](cef::mojom::RequestParamsPtr params,
                           const RenderFrameType& render_frame) {
                          render_frame->LoadRequest(std::move(params));
                        },
                        std::move(params)));

  auto browser = GetBrowserHostBase();
  if (browser) {
    browser->OnSetFocus(FOCUS_SOURCE_NAVIGATION);
  }
}

void CefFrameHostImpl::LoadURLWithExtras(const std::string& url,
                                         const content::Referrer& referrer,
                                         ui::PageTransition transition,
                                         const std::string& extra_headers) {
  // Any necessary fixup will occur in LoadRequest.
  GURL gurl = url_util::MakeGURL(url, /*fixup=*/false);

  if (is_main_frame_) {
    // Load via the browser using NavigationController.
    auto browser = GetBrowserHostBase();
    if (browser) {
      content::OpenURLParams params(
          gurl, referrer, WindowOpenDisposition::CURRENT_TAB, transition,
          /*is_renderer_initiated=*/false);
      params.extra_headers = extra_headers;
      params.user_gesture = false;

      browser->LoadMainFrameURL(params);
    }
  } else {
    auto params = cef::mojom::RequestParams::New();
    params->url = gurl;
    params->referrer =
        blink::mojom::Referrer::New(referrer.url, referrer.policy);
    params->headers = extra_headers;
    LoadRequest(std::move(params));
  }
}

void CefFrameHostImpl::ReadDocument(
    cef::mojom::DocumentFormat format,
    cef::mojom::RenderFrame::ReadDocumentCallback callback) {
  SendToRenderFrame(
      __FUNCTION__,
      base::BindOnce(
          [](cef::mojom::DocumentFormat format,
             cef::mojom::RenderFrame::ReadDocumentCallback callback,
             const RenderFrameType& render_frame) {
            render_frame->ReadDocument(format, std::move(callback));
          },
          format, mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                      std::move(callback), base::ReadOnlySharedMemoryRegion())));
}

void CefFrameHostImpl::EvaluateForVimbrowser(
    const blink::DocumentToken& document,
    base::TimeTicks deadline,
    std::string source,
    cef::mojom::RenderFrame::EvaluateForVimbrowserCallback callback) {
  SendToRenderFrame(
      __FUNCTION__,
      base::BindOnce(
          [](const blink::DocumentToken& document, base::TimeTicks deadline,
             const std::string& source,
             cef::mojom::RenderFrame::EvaluateForVimbrowserCallback callback,
             const RenderFrameType& render_frame) {
            if (base::TimeTicks::Now() < deadline) {
              render_frame->EvaluateForVimbrowser(document, deadline, source,
                                                  std::move(callback));
            } else {
              std::move(callback).Run("ERR js command timed out\n");
            }
          },
          document, deadline, std::move(source), std::move(callback)));
}

void CefFrameHostImpl::SendJavaScript(const std::u16string& jsCode,
                                      const std::string& scriptUrl,
                                      int startLine) {
  if (jsCode.empty()) {
    return;
  }
  if (startLine <= 0) {
    // A value of 0 is v8::Message::kNoLineNumberInfo in V8. There is code in
    // V8 that will assert on that value (e.g. V8StackTraceImpl::Frame::Frame
    // if a JS exception is thrown) so make sure |startLine| > 0.
    startLine = 1;
  }

  SendToRenderFrame(
      __FUNCTION__,
      base::BindOnce(
          [](const std::u16string& jsCode, const std::string& scriptUrl,
             int startLine, const RenderFrameType& render_frame) {
            render_frame->SendJavaScript(jsCode, scriptUrl, startLine);
          },
          jsCode, scriptUrl, startLine));
}

content::RenderFrameHost* CefFrameHostImpl::GetRenderFrameHost() const {
  CEF_REQUIRE_UIT();
  return render_frame_host_;
}

bool CefFrameHostImpl::IsSameFrame(content::RenderFrameHost* frame_host) const {
  CEF_REQUIRE_UIT();
  // Shortcut in case the RFH objects match.
  if (render_frame_host_ == frame_host) {
    return true;
  }

  // Frame tokens should match even if we're currently detached or the RFH
  // object has changed.
  return frame_token_ && *frame_token_ == frame_host->GetGlobalFrameToken();
}

bool CefFrameHostImpl::IsDetached() const {
  return !GetRenderFrameHost();
}

std::pair<bool, bool> CefFrameHostImpl::Detach(DetachReason reason,
                                               bool is_current_main_frame) {
  CEF_REQUIRE_UIT();

  // Should not be called for temporary frames.
  CHECK(!is_temporary());

  // Must be a main frame if |is_current_main_frame| is true.
  CHECK(!is_current_main_frame || is_main_frame_);

  const bool is_bound = render_frame_.is_bound();
  if (is_bound) {
    if (VLOG_IS_ON(1)) {
      std::string reason_str;
      switch (reason) {
        case DetachReason::RENDER_FRAME_DELETED:
          reason_str = "RENDER_FRAME_DELETED";
          break;
        case DetachReason::NEW_MAIN_FRAME:
          reason_str = "NEW_MAIN_FRAME";
          break;
        case DetachReason::BROWSER_DESTROYED:
          reason_str = "BROWSER_DESTROYED";
          break;
      };

      DVLOG(1) << __func__ << ": " << GetDebugString()
               << " detached (reason=" << reason_str << ")";
    }
    render_frame_.reset();
  }

  if (render_frame_host_) {
    DVLOG(1) << __func__ << ": " << GetDebugString() << " host cleared";
    render_frame_host_ = nullptr;
  }

  // This method may be called multiple times (e.g. from CefBrowserInfo
  // SetMainFrame and RemoveFrame).
  bool is_first_complete_detach = false;

  if (!is_current_main_frame) {
    {
      base::AutoLock lock_scope(state_lock_);
      if (browser_info_) {
        DVLOG(1) << __func__ << ": " << GetDebugString() << " invalidated";
        is_first_complete_detach = true;
        browser_info_ = nullptr;
      }
    }
  }

  return std::make_pair(is_bound, is_first_complete_detach);
}

void CefFrameHostImpl::MaybeAttach(
    scoped_refptr<CefBrowserInfo> browser_info,
    content::RenderFrameHost* render_frame_host) {
  CEF_REQUIRE_UIT();
  if (render_frame_host_ == render_frame_host) {
    // Nothing to do here.
    return;
  }

  // Should not be called for temporary frames.
  CHECK(!is_temporary());

  // We expect that either this frame has never attached (e.g. when swapping
  // from speculative to non-speculative) or Detach() was called previously
  // (e.g. when exiting the bfcache).
  CHECK(!render_frame_.is_bound());

  // The RFH may change but the frame token should remain the same.
  CHECK(*frame_token_ == render_frame_host->GetGlobalFrameToken());

  {
    base::AutoLock lock_scope(state_lock_);
    browser_info_ = browser_info;
  }

  DVLOG(1) << __func__ << ": " << GetDebugString() << " host changed";
  render_frame_host_ = render_frame_host;
  RefreshAttributes();
}

// This equates to (TT_EXPLICIT | TT_DIRECT_LOAD_FLAG).
const ui::PageTransition CefFrameHostImpl::kPageTransitionExplicit =
    static_cast<ui::PageTransition>(ui::PAGE_TRANSITION_TYPED |
                                    ui::PAGE_TRANSITION_FROM_ADDRESS_BAR);

scoped_refptr<CefBrowserInfo> CefFrameHostImpl::GetBrowserInfo() const {
  base::AutoLock lock_scope(state_lock_);
  return browser_info_;
}

CefRefPtr<CefBrowserHostBase> CefFrameHostImpl::GetBrowserHostBase() const {
  if (auto browser_info = GetBrowserInfo()) {
    return browser_info->browser();
  }
  return nullptr;
}

void CefFrameHostImpl::SendToRenderFrame(const std::string& function_name,
                                         RenderFrameAction action) {
  if (!CEF_CURRENTLY_ON_UIT()) {
    CEF_POST_TASK(CEF_UIT,
                  base::BindOnce(&CefFrameHostImpl::SendToRenderFrame, this,
                                 function_name, std::move(action)));
    return;
  }

  if (is_temporary()) {
    LOG(WARNING) << function_name
                 << " sent to temporary subframe will be ignored.";
    return;
  } else if (!render_frame_host_) {
    // We've been detached.
    LOG(WARNING) << function_name << " sent to detached " << GetDebugString()
                 << " will be ignored";
    return;
  }

  // Never route an operation to a speculative, frozen, detached or PDFium
  // frame. A dropped callback completes the caller via its default handler.
  if (!render_frame_host_->IsRenderFrameLive() ||
      !render_frame_host_->IsActive() ||
      render_frame_host_->GetProcess()->IsPdf()) {
    return;
  }

  if (!render_frame_.is_bound()) {
    render_frame_host_->GetRemoteAssociatedInterfaces()->GetInterface(
        &render_frame_);
    render_frame_.reset_on_disconnect();
  }

  std::move(action).Run(render_frame_);
}

std::string CefFrameHostImpl::GetDebugString() const {
  return "frame " +
         (frame_token_ ? frame_util::GetFrameDebugString(*frame_token_)
                       : "(null)") +
         (is_main_frame_ ? " (main)" : " (sub)");
}
