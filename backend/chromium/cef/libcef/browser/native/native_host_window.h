// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_NATIVE_NATIVE_HOST_WINDOW_H_
#define CEF_LIBCEF_BROWSER_NATIVE_NATIVE_HOST_WINDOW_H_
#pragma once

#include <memory>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "build/build_config.h"
#include "cef/include/cef_base.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"

namespace content {
class WebContents;
}

namespace input {
struct NativeWebKeyboardEvent;
}

namespace views {
class Widget;
}

class CefBrowserHostBase;
class CefJavaScriptDialogRunner;
class CefMenuRunner;
#if BUILDFLAG(IS_LINUX)
class CefWindowX11;
#endif

// The X11 window or NSView of a page that isn't hosted by a BrowserView,
// which today means document Picture-in-Picture.
class CefNativeHostWindow final {
 public:
  static std::unique_ptr<CefNativeHostWindow> Create(const CefWindowInfo& info);

  CefNativeHostWindow(const CefNativeHostWindow&) = delete;
  CefNativeHostWindow& operator=(const CefNativeHostWindow&) = delete;
  ~CefNativeHostWindow();

  // Create and show the window around |web_contents|. The window keeps
  // |browser| alive until BrowserDestroyed().
  bool CreateHostWindow(CefBrowserHostBase* browser,
                        content::WebContents* web_contents,
                        SkColor background_color,
                        base::RepeatingClosure on_bounds_changed);
  // Ask the window to close through the OS.
  void CloseHostWindow();
  void WebContentsDestroyed();
  void BrowserDestroyed(CefBrowserHostBase* browser);

  views::Widget* GetWidget() const;
  void SetFocus(bool focus);
  // Move and resize the window, or say where it opens, in screen DIP.
  void SetBounds(const gfx::Rect& bounds);
  gfx::Point GetScreenPoint(const gfx::Point& view, bool want_dip_coords) const;
  bool HandleKeyboardEvent(const input::NativeWebKeyboardEvent& event);
  std::unique_ptr<CefJavaScriptDialogRunner> CreateJavaScriptDialogRunner();
  std::unique_ptr<CefMenuRunner> CreateMenuRunner();

#if BUILDFLAG(IS_LINUX)
  // Tell the renderer where the window moved to.
  void UpdateScreenBounds();
  void SizeTo(int width, int height);
#endif

 private:
  explicit CefNativeHostWindow(const CefWindowInfo& info);

  CefWindowInfo info_;
  raw_ptr<content::WebContents> web_contents_ = nullptr;
  bool created_ = false;

#if BUILDFLAG(IS_LINUX)
  void WidgetDeleted();

  // Deleted along with its X11 root window.
  raw_ptr<views::Widget> widget_ = nullptr;
  raw_ptr<CefWindowX11> x11_window_ = nullptr;
  base::WeakPtrFactory<CefNativeHostWindow> weak_ptr_factory_{this};
#else
  struct Delegate;
  std::unique_ptr<Delegate> delegate_;
#endif
};

#endif  // CEF_LIBCEF_BROWSER_NATIVE_NATIVE_HOST_WINDOW_H_
