// Copyright (c) 2015 The Chromium Embedded Framework Authors.
// Portions copyright (c) 2011 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_BROWSER_PLATFORM_DELEGATE_H_
#define CEF_LIBCEF_BROWSER_BROWSER_PLATFORM_DELEGATE_H_
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "build/build_config.h"
#include "cef/include/cef_browser.h"
#include "cef/include/cef_client.h"
#include "cef/include/internal/cef_types_wrappers.h"
#include "cef/include/views/cef_browser_view.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"

namespace content {
class RenderViewHost;
class WebContents;
}  // namespace content

namespace input {
struct NativeWebKeyboardEvent;
}

namespace views {
class Widget;
}

namespace web_modal {
class WebContentsModalDialogHost;
}

struct CefBrowserCreateParams;
class AlloyWebContentsDialogHelper;
class CefBrowserHostBase;
class CefBrowserViewImpl;
class CefJavaScriptDialogRunner;
class CefMenuRunner;
class CefNativeHostWindow;
class CefSmoothScroll;

// Owns a page's WebContents, connects it to the surface that displays it and
// feeds it native input. Pages live in a BrowserView. A document
// Picture-in-Picture page has a native host window instead. There is exactly
// one instance per browser and all methods are called on the UI thread.
class CefBrowserPlatformDelegate final {
 public:
  static std::unique_ptr<CefBrowserPlatformDelegate> Create(
      const CefBrowserCreateParams& create_params);

  CefBrowserPlatformDelegate(const CefBrowserPlatformDelegate&) = delete;
  CefBrowserPlatformDelegate& operator=(const CefBrowserPlatformDelegate&) =
      delete;
  ~CefBrowserPlatformDelegate();

  // Create a page in the profile selected by |create_params|, which defaults
  // to the global request context.
  static std::unique_ptr<content::WebContents> CreateWebContents(
      CefBrowserCreateParams& create_params);

  // Called once, before the browser exists. |owned_contents| is empty for a
  // popup until Chromium hands it over through TakeWebContents().
  void WebContentsCreated(content::WebContents* web_contents,
                          std::unique_ptr<content::WebContents> owned_contents);
  void TakeWebContents(std::unique_ptr<content::WebContents> web_contents);

  // True while Chromium still owns the page, including during its destruction.
  // The browser must not be destroyed in that time.
  bool IsAwaitingWebContents() const {
    return web_contents_ && !owned_web_contents_;
  }

  // Called once, before BrowserDestroyed().
  void WebContentsDestroyed(content::WebContents* web_contents);

  void RenderViewCreated(content::RenderViewHost* render_view_host);
  void RenderViewReady();

  // Called once each, around the lifetime of the owning browser. They must
  // not notify the client. BrowserDestroyed() clears all references to it.
  void BrowserCreated(CefBrowserHostBase* browser);
  void BrowserDestroyed(CefBrowserHostBase* browser);

  // Tell the BrowserView's client about the browser.
  void NotifyBrowserCreated();
  void NotifyBrowserDestroyed();

  // Create the native host window, if this page needs one.
  bool CreateHostWindow();
  // Ask the window that hosts the browser to close.
  void CloseHostWindow();
  CefWindowHandle GetHostWindowHandle() const;
  views::Widget* GetWindowWidget() const;

  bool IsViewsHosted() const { return !native_window_; }
  CefRefPtr<CefBrowserView> GetBrowserView() const;
  void SetBrowserView(CefRefPtr<CefBrowserView> browser_view);

  // Return a strong reference until the popup is attached to its owner.
  CefRefPtr<CefBrowserView> CreatePopupView(
      const CefBrowserSettings& settings,
      CefRefPtr<CefClient> client,
      CefBrowserPlatformDelegate* new_platform_delegate,
      bool is_devtools);

  // Called immediately after CefLifeSpanHandler::OnAfterCreated() for a popup
  // of this browser. The client may show the new view from here.
  void PopupBrowserCreated(CefBrowserPlatformDelegate* new_platform_delegate,
                           CefBrowserHostBase* new_browser,
                           bool is_devtools);

  // Opaque background used before the first document paints.
  SkColor GetBackgroundColor() const { return background_color_; }

  void WasResized();
  void SetFocus(bool focus);
  void SendCaptureLostEvent();
  void SetAccessibilityState(cef_state_t accessibility_state);

  // Input injected through CefBrowserHost.
  void SendKeyEvent(const CefKeyEvent& event);
  void SendMouseClickEvent(const CefMouseEvent& event,
                           CefBrowserHost::MouseButtonType type,
                           bool mouse_up,
                           int click_count);
  void SendMouseMoveEvent(const CefMouseEvent& event, bool mouse_leave);
  void SendMouseWheelEvent(const CefMouseEvent& event,
                           int delta_x,
                           int delta_y);

  // Browser commands such as entering hint mode. Blink tells these apart from
  // text input meant for the page.
  void SendVimbrowserBrowserCommandKeyEvent(const CefKeyEvent& event);

#if BUILDFLAG(IS_LINUX)
  // The window hosting the browser is about to be moved or resized.
  void NotifyMoveOrResizeStarted();
  // Resize a native host window. BrowserViews are sized by their parent.
  void SizeTo(int width, int height);
#endif

  // Convert from view DIP coordinates to screen coordinates. If
  // |want_dip_coords| is true return DIP instead of device (pixel) coordinates
  // on Linux.
  gfx::Point GetScreenPoint(const gfx::Point& view, bool want_dip_coords) const;

  // Open the specified text in the default text editor.
  void ViewText(const std::string& text);

  // Offer an event the page did not use to the window's shortcuts.
  bool HandleKeyboardEvent(const input::NativeWebKeyboardEvent& event);

  // Returns the OS event handle, if any, associated with |event|.
  CefEventHandle GetEventHandle(
      const input::NativeWebKeyboardEvent& event) const;

  // Null when tab-modal dialogs apply.
  std::unique_ptr<CefJavaScriptDialogRunner> CreateJavaScriptDialogRunner();
  std::unique_ptr<CefMenuRunner> CreateMenuRunner();

  web_modal::WebContentsModalDialogHost* GetWebContentsModalDialogHost() const;
  gfx::Point GetDialogPosition(const gfx::Size& size) const;
  gfx::Size GetMaximumDialogSize() const;

 private:
  CefBrowserPlatformDelegate(CefRefPtr<CefBrowserView> browser_view,
                             std::unique_ptr<CefNativeHostWindow> native_window,
                             SkColor background_color);

  // Attach the common observers. Safe to call again for the same contents.
  void AttachHelpers();

  input::NativeWebKeyboardEvent TranslateWebKeyEvent(
      const CefKeyEvent& event) const;

#if BUILDFLAG(IS_LINUX)
  std::optional<gfx::Rect> GetRootWindowBounds();
#endif

  const SkColor background_color_;

  // Set for a page with its own native window, null for a BrowserView page.
  const std::unique_ptr<CefNativeHostWindow> native_window_;

  // Weak because destruction of the view, which may be the client's last
  // reference, destroys the browser that owns this object.
  base::WeakPtr<CefBrowserViewImpl> browser_view_;

  // Empty for popup browsers between WebContentsCreated() and
  // TakeWebContents(), and forever if the opener is destroyed in between.
  std::unique_ptr<content::WebContents> owned_web_contents_;

  raw_ptr<content::WebContents> web_contents_ = nullptr;
  raw_ptr<CefBrowserHostBase> browser_ = nullptr;

  std::unique_ptr<AlloyWebContentsDialogHelper> dialog_helper_;

  // Created by the first wheel command.
  std::unique_ptr<CefSmoothScroll> smooth_scroll_;

  base::WeakPtrFactory<CefBrowserPlatformDelegate> weak_ptr_factory_{this};
};

#endif  // CEF_LIBCEF_BROWSER_BROWSER_PLATFORM_DELEGATE_H_
