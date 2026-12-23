// Copyright (c) 2012 The Chromium Embedded Framework Authors.
// Portions copyright (c) 2011 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The WebContentsDelegate and WebContentsObserver half of the browser host.

#include "cef/libcef/browser/browser_host_base.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "cef/libcef/browser/browser_context.h"
#include "cef/libcef/browser/browser_event_util.h"
#include "cef/libcef/browser/browser_info.h"
#include "cef/libcef/browser/browser_info_manager.h"
#include "cef/libcef/browser/browser_platform_delegate.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/hang_monitor.h"
#include "cef/libcef/browser/media_access_query.h"
#include "cef/libcef/browser/native/cursor_util.h"
#include "cef/libcef/browser/request_context_impl.h"
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/drag_data_impl.h"
#include "cef/libcef/common/frame_util.h"
#include "cef/libcef/common/net/url_util.h"
#include "cef/libcef/common/request_impl.h"
#include "cef/libcef/common/values_impl.h"
#include "chrome/browser/file_select_helper.h"
#include "chrome/browser/picture_in_picture/picture_in_picture_window_manager.h"
#include "chrome/common/chrome_result_codes.h"
#include "chrome/common/webui_url_constants.h"
#include "components/find_in_page/find_tab_helper.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/zoom/page_zoom.h"
#include "content/browser/gpu/compositor_util.h"
#include "content/browser/renderer_host/render_widget_host_impl.h"
#include "content/public/browser/desktop_media_id.h"
#include "content/public/browser/file_select_listener.h"
#include "content/public/browser/focused_node_details.h"
#include "content/public/browser/keyboard_event_processing_result.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_observer.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/result_codes.h"
#include "content/public/common/url_constants.h"
#include "net/base/net_errors.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/mojom/favicon/favicon_url.mojom.h"
#include "third_party/blink/public/mojom/input/focus_type.mojom.h"
#include "third_party/blink/public/mojom/page/draggable_region.mojom.h"
#include "third_party/blink/public/mojom/widget/platform_widget.mojom-test-utils.h"
#include "third_party/blink/public/mojom/window_features/window_features.mojom.h"

using content::KeyboardEventProcessingResult;

namespace {

void TranslatePopupFeatures(const blink::mojom::WindowFeatures& webKitFeatures,
                            CefPopupFeatures& features) {
  features.x = static_cast<int>(webKitFeatures.bounds.x());
  features.xSet = webKitFeatures.has_x;
  features.y = static_cast<int>(webKitFeatures.bounds.y());
  features.ySet = webKitFeatures.has_y;
  features.width = static_cast<int>(webKitFeatures.bounds.width());
  features.widthSet = webKitFeatures.has_width;
  features.height = static_cast<int>(webKitFeatures.bounds.height());
  features.heightSet = webKitFeatures.has_height;

  features.isPopup = webKitFeatures.is_popup;
}

// List of WebUI hosts that have been tested to work in CEF browsers.
// Do not add new hosts to this list without also manually testing all related
// functionality in CEF.
const char* kAllowedWebUIHosts[] = {
    chrome::kChromeUIAccessibilityHost,
    content::kChromeUIBlobInternalsHost,
    chrome::kChromeUIChromeURLsHost,
    chrome::kChromeUICreditsHost,
    content::kChromeUIGpuHost,
    content::kChromeUIHistogramHost,
    content::kChromeUIIndexedDBInternalsHost,
    chrome::kChromeUILicenseHost,
    content::kChromeUIMediaInternalsHost,
    chrome::kChromeUINetExportHost,
    chrome::kChromeUINetInternalsHost,
    content::kChromeUINetworkErrorHost,
    content::kChromeUINetworkErrorsListingHost,
    content::kChromeUIProcessInternalsHost,
    content::kChromeUIResourcesHost,
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_LINUX)
    chrome::kChromeUISandboxHost,
#endif
    content::kChromeUIServiceWorkerInternalsHost,
    chrome::kChromeUISystemInfoHost,
    chrome::kChromeUITermsHost,
    chrome::kChromeUIThemeHost,
    content::kChromeUITracingHost,
    chrome::kChromeUIVersionHost,
    content::kChromeUIWebRTCInternalsHost,
};

bool IsAllowedWebUIHost(const std::string_view& host) {
  for (auto& allowed_host : kAllowedWebUIHosts) {
    if (base::EqualsCaseInsensitiveASCII(allowed_host, host)) {
      return true;
    }
  }
  return false;
}

class CefWidgetHostInterceptor
    : public blink::mojom::WidgetHostInterceptorForTesting,
      public content::RenderWidgetHostObserver {
 public:
  CefWidgetHostInterceptor(CefRefPtr<CefBrowser> browser,
                           content::RenderWidgetHost* render_widget_host)
      : browser_(browser),
        render_widget_host_(render_widget_host),
        impl_(static_cast<content::RenderWidgetHostImpl*>(render_widget_host)
                  ->widget_host_receiver_for_testing()
                  .SwapImplForTesting(this)) {
    render_widget_host_->AddObserver(this);
  }

  CefWidgetHostInterceptor(const CefWidgetHostInterceptor&) = delete;
  CefWidgetHostInterceptor& operator=(const CefWidgetHostInterceptor&) = delete;

  blink::mojom::WidgetHost* GetForwardingInterface() override { return impl_; }

  // WidgetHostInterceptorForTesting method:
  void SetCursor(const ui::Cursor& cursor) override {
    if (cursor_util::OnCursorChange(browser_, cursor)) {
      // Don't change the cursor.
      return;
    }

    GetForwardingInterface()->SetCursor(cursor);
  }

  // RenderWidgetHostObserver method:
  void RenderWidgetHostDestroyed(
      content::RenderWidgetHost* widget_host) override {
    widget_host->RemoveObserver(this);
    delete this;
  }

 private:
  CefRefPtr<CefBrowser> const browser_;
  const raw_ptr<content::RenderWidgetHost> render_widget_host_;
  const raw_ptr<blink::mojom::WidgetHost> impl_;
};

}  // namespace

bool CefBrowserHostBase::MaybeAllowNavigation(
    content::RenderFrameHost* opener,
    const content::OpenURLParams& params) {
  if (params.url.SchemeIs(content::kChromeUIScheme) &&
      !IsAllowedWebUIHost(params.url.host())) {
    // Block navigation to non-allowlisted WebUI pages.
    LOG(WARNING) << "Navigation to " << params.url.spec() << " is blocked.";
    return false;
  }

  return true;
}

// static
bool CefBrowserHostBase::PreparePopup(
    content::RenderFrameHost* opener,
    const GURL& target_url,
    const content::Referrer& referrer,
    const std::string& frame_name,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& features,
    bool user_gesture,
    bool* no_javascript_access,
    content::WindowCreatedCallback* on_created) {
  CEF_REQUIRE_UIT();
  content::OpenURLParams navigation(target_url, referrer, disposition,
                                    ui::PAGE_TRANSITION_LINK,
                                    /*is_renderer_initiated=*/true);
  navigation.user_gesture = user_gesture;
  auto browser = GetBrowserForHost(opener);
  if (!browser || !browser->MaybeAllowNavigation(opener, navigation)) {
    return false;
  }

  CefBrowserCreateParams params;
  params.client = browser->GetClient();
  params.settings = browser->settings();
  CefWindowInfo window_info;
  window_info.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
  auto handler = params.client ? params.client->GetLifeSpanHandler() : nullptr;
  if (handler) {
    CefPopupFeatures popup;
    TranslatePopupFeatures(features, popup);
    if (popup.xSet) {
      window_info.bounds.x = popup.x;
    }
    if (popup.ySet) {
      window_info.bounds.y = popup.y;
    }
    if (popup.widthSet) {
      window_info.bounds.width = popup.width;
    }
    if (popup.heightSet) {
      window_info.bounds.height = popup.height;
    }
    if (handler->OnBeforePopup(
            browser.get(), browser->GetFrameForHost(opener), target_url.spec(),
            frame_name, static_cast<cef_window_open_disposition_t>(disposition),
            user_gesture, popup, window_info, params.client, params.settings,
            no_javascript_access)) {
      return false;
    }
  }

  if (!browser->platform_delegate()) {
    return false;
  }
  params.SetWindowInfo(window_info);
  params.popup_with_views_hosted_opener =
      CefContext::Get()->settings().use_views_default_popup ||
      (handler &&
       disposition != WindowOpenDisposition::NEW_PICTURE_IN_PICTURE &&
       browser->HasView());

  // The request owns everything up to the handoff. A failed creation simply
  // drops this closure, including the unadopted client's placement data.
  *on_created = base::BindOnce(
      [](int opener_id, CefRefPtr<CefClient> client,
         CefBrowserSettings settings,
         std::unique_ptr<CefBrowserPlatformDelegate> platform,
         content::WebContents* source, content::WebContents* popup) {
        auto parent = GetBrowserForContents(source);
        if (!parent || parent->GetIdentifier() != opener_id ||
            source->GetDelegate() != parent.get() ||
            !parent->platform_delegate()) {
          return;
        }
        // Content owns the popup until AddNewContents. Attach observers in
        // time for the first navigation, using the opener's request context.
        auto info =
            CefBrowserInfoManager::GetInstance()->CreateBrowserInfo(true);
        CreateInternal(settings, client, popup, /*owned_contents=*/nullptr,
                       info, parent, /*is_devtools_popup=*/false,
                       parent->request_context(), std::move(platform));
      },
      browser->GetIdentifier(), params.client, params.settings,
      CefBrowserPlatformDelegate::Create(params));
  return true;
}

// |source| may be NULL for navigations in the current tab, or if the
// navigation originates from a guest view via MaybeAllowNavigation.
content::WebContents* CefBrowserHostBase::OpenURLFromTab(
    content::WebContents* source,
    const content::OpenURLParams& params,
    base::OnceCallback<void(content::NavigationHandle&)>
        navigation_handle_callback) {
  bool cancel = false;

  if (auto c = client_) {
    if (auto handler = c->GetRequestHandler()) {
      // May return nullptr for omnibox navigations.
      auto frame = GetFrameForHost(content::RenderFrameHost::FromID(
          params.source_render_process_id, params.source_render_frame_id));
      if (!frame) {
        frame = GetMainFrame();
      }
      cancel = handler->OnOpenURLFromTab(
          this, frame, params.url.spec(),
          static_cast<cef_window_open_disposition_t>(params.disposition),
          params.user_gesture);
    }
  }

  if (cancel) {
    return nullptr;
  }

  // Start a navigation in the current browser that will result in the
  // creation of a new render process.
  // TODO: Do something with |navigation_handle_callback|.
  LoadMainFrameURL(params);
  return web_contents();
}

content::WebContents* CefBrowserHostBase::AddNewContents(
    content::WebContents* source,
    std::unique_ptr<content::WebContents> new_contents,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    bool user_gesture,
    bool* was_blocked) {
  auto* new_contents_ptr = new_contents.get();
  auto owner = GetBrowserForContents(new_contents_ptr);
  if (!owner || !owner->platform_delegate_) {
    // Nobody adopted the popup, or its browser is already gone. Drop it.
    return nullptr;
  }
  owner->platform_delegate_->TakeWebContents(std::move(new_contents));
  if (owner->window_destroyed_) {
    // The popup lost its view while Content still owned the page. Finish the
    // close that was waiting for this handoff.
    owner->CloseContents(new_contents_ptr);
    return nullptr;
  }
  return new_contents_ptr;
}

void CefBrowserHostBase::LoadingStateChanged(content::WebContents* source,
                                             bool should_show_loading_ui) {
  const int current_index =
      source->GetController().GetLastCommittedEntryIndex();
  const int max_index = source->GetController().GetEntryCount() - 1;

  const bool is_loading = source->IsLoading();
  const bool can_go_back = (current_index > 0);
  const bool can_go_forward = (current_index < max_index);

  // This method may be called multiple times in a row with |is_loading|
  // true as a result of https://crrev.com/5e750ad0. Ignore the 2nd+ times.
  if (is_loading_ == is_loading && can_go_back_ == can_go_back &&
      can_go_forward_ == can_go_forward) {
    return;
  }

  {
    base::AutoLock lock_scope(state_lock_);
    is_loading_ = is_loading;
    can_go_back_ = can_go_back;
    can_go_forward_ = can_go_forward;
  }

  if (auto c = client_) {
    if (auto handler = c->GetLoadHandler()) {
      auto navigation_lock = browser_info_->CreateNavigationLock();
      handler->OnLoadingStateChange(this, is_loading, can_go_back,
                                    can_go_forward);
    }
  }
}

void CefBrowserHostBase::CloseContents(content::WebContents* source) {
  CEF_REQUIRE_UIT();

  if (destruction_state_ == DESTRUCTION_STATE_COMPLETED) {
    return;
  }

  // The client can drop the last view, and with it this browser, in DoClose().
  CefRefPtr<CefBrowserHostBase> keep_alive(this);

  // Ask the client unless the window is already gone.
  if (client_ && !window_destroyed_) {
    CefRefPtr<CefLifeSpanHandler> handler = client_->GetLifeSpanHandler();
    if (handler && handler->DoClose(this)) {
      // The client cancelled the close, or handled it by removing the view.
      // Removal has already called WindowDestroyed(), which owns the state.
      if (!window_destroyed_) {
        destruction_state_ = DESTRUCTION_STATE_NONE;
      }
      return;
    }
  }

  if (destruction_state_ == DESTRUCTION_STATE_COMPLETED) {
    return;
  }
  destruction_state_ = DESTRUCTION_STATE_ACCEPTED;

  if (!window_destroyed_) {
    // A window exists so try to close it using the platform method. Will
    // result in a call to WindowDestroyed() if/when the window is destroyed
    // via the platform window destruction mechanism.
    platform_delegate_->CloseHostWindow();
    return;
  }

  if (platform_delegate_->IsAwaitingWebContents()) {
    // Content still owns this popup and may be using it further up the stack.
    // It either hands the page to AddNewContents() or destroys it with the
    // opener, which arrives in WebContentsDestroyed(). Both resume the close.
    return;
  }

  if (source) {
    // Try to fast shutdown the associated process.
    source->GetPrimaryMainFrame()->GetProcess()->FastShutdownIfPossible(1,
                                                                        false);
  }

  // No window exists. Destroy the browser immediately. Don't call other
  // browser methods after calling DestroyBrowser().
  DestroyBrowser();
}

void CefBrowserHostBase::SetContentsBounds(content::WebContents* source,
                                           const gfx::Rect& bounds) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      handler->OnContentsBoundsChange(
          this, {bounds.x(), bounds.y(), bounds.width(), bounds.height()});
    }
  }
}

void CefBrowserHostBase::UpdateTargetURL(content::WebContents* source,
                                         const GURL& url) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      handler->OnStatusMessage(this, url.spec());
    }
  }
}

bool CefBrowserHostBase::DidAddMessageToConsole(
    content::WebContents* source,
    blink::mojom::ConsoleMessageLevel log_level,
    const std::u16string& message,
    int32_t line_no,
    const std::u16string& source_id) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      // Use LOGSEVERITY_DEBUG for unrecognized |level| values.
      cef_log_severity_t cef_level = LOGSEVERITY_DEBUG;
      switch (log_level) {
        case blink::mojom::ConsoleMessageLevel::kVerbose:
          cef_level = LOGSEVERITY_DEBUG;
          break;
        case blink::mojom::ConsoleMessageLevel::kInfo:
          cef_level = LOGSEVERITY_INFO;
          break;
        case blink::mojom::ConsoleMessageLevel::kWarning:
          cef_level = LOGSEVERITY_WARNING;
          break;
        case blink::mojom::ConsoleMessageLevel::kError:
          cef_level = LOGSEVERITY_ERROR;
          break;
      }

      return handler->OnConsoleMessage(this, cef_level, message, source_id,
                                       line_no);
    }
  }

  return false;
}

void CefBrowserHostBase::ContentsZoomChange(bool zoom_in) {
  zoom::PageZoom::Zoom(
      web_contents(), zoom_in ? content::PAGE_ZOOM_IN : content::PAGE_ZOOM_OUT);
}

void CefBrowserHostBase::BeforeUnloadFired(content::WebContents* source,
                                           bool proceed,
                                           bool* proceed_to_fire_unload) {
  if (destruction_state_ == DESTRUCTION_STATE_ACCEPTED || proceed) {
    *proceed_to_fire_unload = true;
  } else if (!proceed) {
    *proceed_to_fire_unload = false;
    destruction_state_ = DESTRUCTION_STATE_NONE;
  }
}

bool CefBrowserHostBase::TakeFocus(content::WebContents* source, bool reverse) {
  if (auto c = client_) {
    if (auto handler = c->GetFocusHandler()) {
      handler->OnTakeFocus(this, !reverse);
    }
  }

  return false;
}

void CefBrowserHostBase::CanDownload(const GURL& url,
                                     const std::string& request_method,
                                     base::OnceCallback<void(bool)> callback) {
  bool allow = true;

  if (auto c = client_) {
    if (auto handler = c->GetDownloadHandler()) {
      allow = handler->CanDownload(this, url.spec(), request_method);
    }
  }

  std::move(callback).Run(allow);
}

KeyboardEventProcessingResult CefBrowserHostBase::PreHandleKeyboardEvent(
    content::WebContents* source,
    const input::NativeWebKeyboardEvent& event) {
  if (platform_delegate_) {
    if (auto c = client_) {
      if (auto handler = c->GetKeyboardHandler()) {
        CefKeyEvent cef_event;
        if (GetCefKeyEvent(event, cef_event)) {
          cef_event.focus_on_editable_field = focus_on_editable_field_;

          auto event_handle = platform_delegate_->GetEventHandle(event);
          bool is_keyboard_shortcut = false;
          bool result = handler->OnPreKeyEvent(this, cef_event, event_handle,
                                               &is_keyboard_shortcut);
          if (result) {
            return KeyboardEventProcessingResult::HANDLED;
          } else if (is_keyboard_shortcut) {
            return KeyboardEventProcessingResult::NOT_HANDLED_IS_SHORTCUT;
          }
        }
      }
    }
  }

  return KeyboardEventProcessingResult::NOT_HANDLED;
}

bool CefBrowserHostBase::HandleKeyboardEvent(
    content::WebContents* source,
    const input::NativeWebKeyboardEvent& event) {
  // Check to see if event should be ignored.
  if (event.skip_if_unhandled) {
    return false;
  }

  if (platform_delegate_) {
    if (auto c = client_) {
      if (auto handler = c->GetKeyboardHandler()) {
        CefKeyEvent cef_event;
        if (GetCefKeyEvent(event, cef_event)) {
          cef_event.focus_on_editable_field = focus_on_editable_field_;

          auto event_handle = platform_delegate_->GetEventHandle(event);
          if (handler->OnKeyEvent(this, cef_event, event_handle)) {
            return true;
          }
        }
      }
    }
  }

  return platform_delegate_ && platform_delegate_->HandleKeyboardEvent(event);
}

bool CefBrowserHostBase::CanDragEnter(content::WebContents* source,
                                      const content::DropData& data,
                                      blink::DragOperationsMask mask) {
  CefRefPtr<CefDragHandler> handler;
  if (client_) {
    handler = client_->GetDragHandler();
  }
  if (handler) {
    CefRefPtr<CefDragDataImpl> drag_data(new CefDragDataImpl(data));
    drag_data->SetReadOnly(true);
    if (handler->OnDragEnter(
            this, drag_data.get(),
            static_cast<CefDragHandler::DragOperationsMask>(mask))) {
      return false;
    }
  }
  return true;
}

void CefBrowserHostBase::RendererUnresponsive(
    content::WebContents* source,
    content::RenderWidgetHost* render_widget_host,
    base::RepeatingClosure hang_monitor_restarter) {
  hang_monitor::RendererUnresponsive(this, render_widget_host,
                                     hang_monitor_restarter);
}

void CefBrowserHostBase::RendererResponsive(
    content::WebContents* source,
    content::RenderWidgetHost* render_widget_host) {
  hang_monitor::RendererResponsive(this, render_widget_host);
}

content::JavaScriptDialogManager*
CefBrowserHostBase::GetJavaScriptDialogManager(content::WebContents* source) {
  return GetJavaScriptDialogManager();
}

void CefBrowserHostBase::RunFileChooser(
    content::RenderFrameHost* render_frame_host,
    scoped_refptr<content::FileSelectListener> listener,
    const blink::mojom::FileChooserParams& params) {
  // This will eventually call into CefFileDialogManager.
  FileSelectHelper::RunFileChooser(render_frame_host, std::move(listener),
                                   params);
}

void CefBrowserHostBase::EnterFullscreenModeForTab(
    content::RenderFrameHost* requesting_frame,
    const blink::mojom::FullscreenOptions& options) {
  OnFullscreenModeChange(/*fullscreen=*/true);
  WasResized();
}

void CefBrowserHostBase::ExitFullscreenModeForTab(
    content::WebContents* web_contents) {
  OnFullscreenModeChange(/*fullscreen=*/false);
  WasResized();
}

bool CefBrowserHostBase::IsFullscreenForTabOrPending(
    const content::WebContents* web_contents) {
  return is_fullscreen_;
}

blink::mojom::DisplayMode CefBrowserHostBase::GetDisplayMode(
    const content::WebContents* web_contents) {
  return is_fullscreen_ ? blink::mojom::DisplayMode::kFullscreen
                        : blink::mojom::DisplayMode::kBrowser;
}

void CefBrowserHostBase::FindReply(content::WebContents* web_contents,
                                   int request_id,
                                   int number_of_matches,
                                   const gfx::Rect& selection_rect,
                                   int active_match_ordinal,
                                   bool final_update) {
  auto* find_in_page =
      find_in_page::FindTabHelper::FromWebContents(web_contents);
  find_in_page->HandleFindReply(request_id, number_of_matches, selection_rect,
                                active_match_ordinal, final_update);
  if (find_in_page->find_result() == last_search_result_) {
    return;
  }
  last_search_result_ = find_in_page->find_result();

  if (auto handler = client_ ? client_->GetFindHandler() : nullptr) {
    const auto& details = last_search_result_;
    const gfx::Rect& rect = details.selection_rect();
    handler->OnFindResult(
        this, details.request_id(), details.number_of_matches(),
        CefRect(rect.x(), rect.y(), rect.width(), rect.height()),
        details.active_match_ordinal(), details.final_update());
  }
}

void CefBrowserHostBase::UpdatePreferredSize(content::WebContents* source,
                                             const gfx::Size& pref_size) {
#if BUILDFLAG(IS_LINUX)
  if (platform_delegate_) {
    platform_delegate_->SizeTo(pref_size.width(), pref_size.height());
  }
#endif
}

void CefBrowserHostBase::ResizeDueToAutoResize(content::WebContents* source,
                                               const gfx::Size& new_size) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      if (handler->OnAutoResize(this,
                                CefSize(new_size.width(), new_size.height()))) {
        return;
      }
    }
  }

  // Default handling: update preferred size.
  UpdatePreferredSize(source, new_size);
}

void CefBrowserHostBase::RequestMediaAccessPermission(
    content::WebContents* web_contents,
    const content::MediaStreamRequest& request,
    content::MediaResponseCallback callback) {
  auto returned_callback = media_access_query::RequestMediaAccessPermission(
      this, request, std::move(callback), /*default_disallow=*/true);
  // Callback should not be returned.
  DCHECK(returned_callback.is_null());
}

bool CefBrowserHostBase::CheckMediaAccessPermission(
    content::RenderFrameHost* render_frame_host,
    const url::Origin& security_origin,
    blink::mojom::MediaStreamType type) {
  return media_access_query::CheckMediaAccessPermission(this, render_frame_host,
                                                        security_origin, type);
}

content::PictureInPictureResult CefBrowserHostBase::EnterPictureInPicture(
    content::WebContents* web_contents) {
  return PictureInPictureWindowManager::GetInstance()
      ->EnterVideoPictureInPicture(web_contents);
}

void CefBrowserHostBase::ExitPictureInPicture() {
  PictureInPictureWindowManager::GetInstance()->ExitPictureInPicture();
}

bool CefBrowserHostBase::IsBackForwardCacheSupported(
    content::WebContents& web_contents) {
  return true;
}

content::PreloadingEligibility CefBrowserHostBase::IsPrerender2Supported(
    content::WebContents& web_contents,
    content::PreloadingTriggerType trigger_type) {
  // Prerender is not supported in CEF. See issue #3664.
  return content::PreloadingEligibility::kPreloadingDisabled;
}

void CefBrowserHostBase::RenderFrameCreated(
    content::RenderFrameHost* render_frame_host) {
  browser_info_->MaybeCreateFrame(render_frame_host);
  if (render_frame_host->GetParent() == nullptr) {
    auto render_view_host = render_frame_host->GetRenderViewHost();
    auto base_background_color = platform_delegate_->GetBackgroundColor();
    if (browser_info_ && browser_info_->is_popup()) {
      // force reset page base background color because popup window won't get
      // the page base background from web_contents at the creation time
      web_contents()->SetPageBaseBackgroundColor(SkColor());
      web_contents()->SetPageBaseBackgroundColor(base_background_color);
    }
    if (render_view_host->GetWidget() &&
        render_view_host->GetWidget()->GetView()) {
      render_view_host->GetWidget()->GetView()->SetBackgroundColor(
          base_background_color);
    }

    platform_delegate_->RenderViewCreated(render_view_host);
  }
}

void CefBrowserHostBase::RenderFrameHostChanged(
    content::RenderFrameHost* old_host,
    content::RenderFrameHost* new_host) {
  // Update tracking for the RFH.
  RenderFrameCreated(new_host);
}

void CefBrowserHostBase::RenderFrameHostStateChanged(
    content::RenderFrameHost* host,
    content::RenderFrameHost::LifecycleState old_state,
    content::RenderFrameHost::LifecycleState new_state) {
  browser_info_->FrameHostStateChanged(host, old_state, new_state);
}

void CefBrowserHostBase::RenderFrameDeleted(
    content::RenderFrameHost* render_frame_host) {
  browser_info_->RemoveFrame(render_frame_host);

  if (focused_frame_ && focused_frame_->IsSameFrame(render_frame_host)) {
    SetFocusedFrame(nullptr);
  }
}

void CefBrowserHostBase::RenderWidgetCreated(
    content::RenderWidgetHost* render_widget_host) {
  new CefWidgetHostInterceptor(this, render_widget_host);
}

void CefBrowserHostBase::RenderViewReady() {
  platform_delegate_->RenderViewReady();

  ConfigureAutoResize();

  if (auto c = client_) {
    if (auto handler = c->GetRequestHandler()) {
      handler->OnRenderViewReady(this);
    }
  }
}

void CefBrowserHostBase::PrimaryMainFrameRenderProcessGone(
    base::TerminationStatus status) {
  static_assert(static_cast<int>(CEF_RESULT_CODE_CHROME_FIRST) ==
                    static_cast<int>(CHROME_RESULT_CODE_CHROME_START),
                "CEF_RESULT_CODE_CHROME_FIRST must match "
                "chrome::RESULT_CODE_CHROME_START");
  static_assert(static_cast<int>(CEF_RESULT_CODE_CHROME_LAST) ==
                    static_cast<int>(CHROME_RESULT_CODE_CHROME_LAST_CODE),
                "CEF_RESULT_CODE_CHROME_LAST must match "
                "chrome::RESULT_CODE_CHROME_LAST_CODE");

  cef_termination_status_t ts = TS_ABNORMAL_TERMINATION;
  if (status == base::TERMINATION_STATUS_PROCESS_WAS_KILLED) {
    ts = TS_PROCESS_WAS_KILLED;
  } else if (status == base::TERMINATION_STATUS_PROCESS_CRASHED) {
    ts = TS_PROCESS_CRASHED;
  } else if (status == base::TERMINATION_STATUS_OOM) {
    ts = TS_PROCESS_OOM;
  } else if (status == base::TERMINATION_STATUS_LAUNCH_FAILED) {
    ts = TS_LAUNCH_FAILED;
  } else if (status != base::TERMINATION_STATUS_ABNORMAL_TERMINATION) {
    return;
  }

  if (auto c = client_) {
    if (auto handler = c->GetRequestHandler()) {
      int error_code = web_contents()->GetCrashedErrorCode();
      auto navigation_lock = browser_info_->CreateNavigationLock();
      handler->OnRenderProcessTerminated(
          this, ts, error_code, content::CrashExitCodeToString(error_code));
    }
  }
}

void CefBrowserHostBase::OnFrameFocused(
    content::RenderFrameHost* render_frame_host) {
  CefRefPtr<CefFrameHostImpl> frame = static_cast<CefFrameHostImpl*>(
      browser_info_->GetFrameForHost(render_frame_host).get());
  if (!frame || frame->IsFocused()) {
    return;
  }

  CefRefPtr<CefFrameHostImpl> previous_frame = focused_frame_;

  if (!previous_frame) {
    // The main frame is focused by default.
    previous_frame = browser_info_->GetMainFrame();
  }

  if (previous_frame->GetIdentifier() != frame->GetIdentifier()) {
    previous_frame->SetFocused(false);
    frame->SetFocused(true);
  }

  // A null focused frame stands for the main frame.
  SetFocusedFrame(frame->IsMain() ? nullptr : frame);
}

void CefBrowserHostBase::PrimaryMainDocumentElementAvailable() {
  SetHasDocument(true);

  if (auto c = client_) {
    if (auto handler = c->GetRequestHandler()) {
      handler->OnDocumentAvailableInMainFrame(this);
    }
  }
}

void CefBrowserHostBase::OnAudioStateChanged(bool audible) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      handler->OnAudioStateChanged(this, audible);
    }
  }
}

void CefBrowserHostBase::LoadProgressChanged(double progress) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      handler->OnLoadingProgressChange(this, progress);
    }
  }
}

void CefBrowserHostBase::DidStopLoading() {
  OnTitleChange(web_contents()->GetTitle());
}

void CefBrowserHostBase::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  const net::Error error_code = navigation_handle->GetNetErrorCode();

  // Skip calls where the navigation has not yet committed and there is no
  // error code. For example, when creating a browser without loading a URL.
  if (!navigation_handle->HasCommitted() && error_code == net::OK) {
    return;
  }

  if (browser_info_->IsClosing()) {
    // Ignore notifications when the browser is closing.
    return;
  }

  if (navigation_handle->IsInPrimaryMainFrame() &&
      navigation_handle->HasCommitted() &&
      !navigation_handle->IsSameDocument()) {
    // A fragment navigation keeps its document. Restoring a suspended page
    // does not create a new document element or fire the availability event.
    SetHasDocument(navigation_handle->IsServedFromBackForwardCache() ||
                   navigation_handle->IsPrerenderedPageActivation());
  }

  const bool is_main_frame = navigation_handle->IsInMainFrame();
  const auto global_id = frame_util::GetGlobalId(navigation_handle);
  const GURL& url =
      (error_code == net::OK ? navigation_handle->GetURL() : GURL());

  // May return NULL when starting a new navigation if the previous navigation
  // caused the renderer process to crash during load.
  CefRefPtr<CefFrameHostImpl> frame =
      browser_info_->GetFrameForGlobalId(global_id);
  if (!frame) {
    if (is_main_frame) {
      frame = browser_info_->GetMainFrame();
    } else {
      frame = browser_info_->CreateTempSubFrame(frame_util::InvalidGlobalId());
    }
  }
  frame->RefreshAttributes();

  if (error_code == net::OK) {
    // The navigation has been committed and there is no error.
    DCHECK(navigation_handle->HasCommitted());

    // Don't call OnLoadStart for same page navigations (fragments,
    // history state).
    if (!navigation_handle->IsSameDocument()) {
      OnLoadStart(frame.get(), navigation_handle->GetPageTransition());
      if (navigation_handle->IsServedFromBackForwardCache()) {
        // We won't get an OnLoadEnd notification from anywhere else.
        OnLoadEnd(frame.get(), navigation_handle->GetURL(), 0);
      }
    }

    if (is_main_frame) {
      OnAddressChange(url);
    }
  } else {
    // The navigation failed with an error. This may happen before commit
    // (e.g. network error) or after commit (e.g. response filter error).
    // If the error happened before commit then this call will originate from
    // RenderFrameHostImpl::OnDidFailProvisionalLoadWithError.
    // OnLoadStart/OnLoadEnd will not be called.
    OnLoadError(frame.get(), navigation_handle->GetURL(), error_code);
  }
}

void CefBrowserHostBase::DidFailLoad(
    content::RenderFrameHost* render_frame_host,
    const GURL& validated_url,
    int error_code) {
  // The navigation failed after commit. OnLoadStart was called so we also
  // call OnLoadEnd.
  auto frame = browser_info_->GetFrameForHost(render_frame_host);
  frame->RefreshAttributes();
  OnLoadError(frame, validated_url, error_code);
  OnLoadEnd(frame, validated_url, error_code);
}

void CefBrowserHostBase::DidFinishLoad(
    content::RenderFrameHost* render_frame_host,
    const GURL& validated_url) {
  auto frame = browser_info_->GetFrameForHost(render_frame_host);
  if (!frame) {
    return;
  }

  frame->RefreshAttributes();

  int http_status_code = 0;
  if (auto response_head = render_frame_host->GetLastResponseHead()) {
    if (response_head->headers) {
      http_status_code = response_head->headers->response_code();
    }
  }

  OnLoadEnd(frame, validated_url, http_status_code);
}

void CefBrowserHostBase::TitleWasSet(content::NavigationEntry* entry) {
  // |entry| may be NULL if a popup is created via window.open and never
  // navigated.
  if (entry) {
    OnTitleChange(entry->GetTitle());
  } else if (web_contents()) {
    OnTitleChange(web_contents()->GetTitle());
  }
}

void CefBrowserHostBase::DidUpdateFaviconURL(
    content::RenderFrameHost* render_frame_host,
    const std::vector<blink::mojom::FaviconURLPtr>& candidates) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      std::vector<CefString> icon_urls;
      for (const auto& icon : candidates) {
        if (icon->icon_type == blink::mojom::FaviconIconType::kFavicon) {
          icon_urls.push_back(icon->icon_url.spec());
        }
      }
      if (!icon_urls.empty()) {
        handler->OnFaviconURLChange(this, icon_urls);
      }
    }
  }
}

void CefBrowserHostBase::OnWebContentsFocused(
    content::RenderWidgetHost* render_widget_host) {
  if (auto c = client_) {
    if (auto handler = c->GetFocusHandler()) {
      handler->OnGotFocus(this);
    }
  }
}

void CefBrowserHostBase::OnFocusChangedInPage(
    const content::FocusedNodeDetails& details) {
  focus_on_editable_field_ =
      details.focus_type != blink::mojom::FocusType::kNone &&
      details.is_editable_node;

  auto c = client_;
  auto handler = c ? c->GetFocusHandler() : nullptr;
  if (!handler) {
    return;
  }
  auto frame = browser_info_->GetFrameForGlobalId(details.frame_id,
                                                  /*prefer_speculative=*/true);
  if (!frame || !frame->IsValid() || !frame->GetRenderFrameHost() ||
      !frame->GetRenderFrameHost()->IsActive()) {
    return;
  }
  using Purpose = blink::mojom::EditablePurpose;
  const char* hint = "";
  switch (details.purpose) {
    case Purpose::kNone:
      break;
    case Purpose::kText:
      hint = "text";
      break;
    case Purpose::kPassword:
      hint = "password";
      break;
    case Purpose::kSearch:
      hint = "search";
      break;
    case Purpose::kUrl:
      hint = "url";
      break;
    case Purpose::kNumber:
      hint = "number";
      break;
  }
  handler->OnEditableFocusChanged(this, frame, hint);
}

void CefBrowserHostBase::WebContentsDestroyed() {
  content::WebContents* contents = web_contents();
  Observe(nullptr);
  DestroyWebContents(contents);

  if (destruction_state_ < DESTRUCTION_STATE_COMPLETED) {
    // We were not called via DestroyBrowser. This can occur when (for example)
    // a pending popup WebContents is destroyed during parent WebContents
    // destruction. Try to close the associated browser now.
    CEF_POST_TASK(CEF_UIT, base::BindOnce(&CefBrowserHostBase::CloseBrowser,
                                          this, /*force_close=*/true));
  }
}

void CefBrowserHostBase::OnAddressChange(const GURL& url) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      // On the handler of an address change.
      handler->OnAddressChange(this, browser_info_->GetMainFrame(), url.spec());
    }
  }
}

void CefBrowserHostBase::OnLoadStart(CefRefPtr<CefFrame> frame,
                                     ui::PageTransition transition_type) {
  if (auto c = client_) {
    if (auto handler = c->GetLoadHandler()) {
      auto navigation_lock = browser_info_->CreateNavigationLock();
      // On the handler that loading has started.
      handler->OnLoadStart(this, frame,
                           static_cast<cef_transition_type_t>(transition_type));
    }
  }
}

void CefBrowserHostBase::OnLoadEnd(CefRefPtr<CefFrame> frame,
                                   const GURL& url,
                                   int http_status_code) {
  if (auto c = client_) {
    if (auto handler = c->GetLoadHandler()) {
      auto navigation_lock = browser_info_->CreateNavigationLock();
      handler->OnLoadEnd(this, frame, http_status_code);
    }
  }
}

void CefBrowserHostBase::OnLoadError(CefRefPtr<CefFrame> frame,
                                     const GURL& url,
                                     int error_code) {
  if (auto c = client_) {
    if (auto handler = c->GetLoadHandler()) {
      auto navigation_lock = browser_info_->CreateNavigationLock();
      // On the handler that loading has failed.
      handler->OnLoadError(this, frame,
                           static_cast<cef_errorcode_t>(error_code),
                           net::ErrorToShortString(error_code), url.spec());
    }
  }
}

void CefBrowserHostBase::OnTitleChange(const std::u16string& title) {
  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      handler->OnTitleChange(this, title);
    }
  }
}

void CefBrowserHostBase::OnFullscreenModeChange(bool fullscreen) {
  if (fullscreen == is_fullscreen_) {
    return;
  }

  is_fullscreen_ = fullscreen;

  if (auto c = client_) {
    if (auto handler = c->GetDisplayHandler()) {
      handler->OnFullscreenModeChange(this, fullscreen);
    }
  }
}

void CefBrowserHostBase::SetHasDocument(bool has_document) {
  base::AutoLock lock_scope(state_lock_);
  has_document_ = has_document;
}

void CefBrowserHostBase::SetFocusedFrame(CefRefPtr<CefFrameHostImpl> frame) {
  // The previous frame is released after the lock.
  base::AutoLock lock_scope(state_lock_);
  focused_frame_.swap(frame);
}
