// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/native/native_host_window.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/javascript_dialog_runner.h"
#include "cef/libcef/browser/menu_runner.h"
#include "cef/libcef/browser/native/menu_runner_views_aura.h"
#include "cef/libcef/browser/native/native_widget_delegate.h"
#include "cef/libcef/browser/native/window_x11.h"
#include "cef/libcef/browser/views/view_util.h"
#include "content/browser/renderer_host/render_widget_host_impl.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/renderer_preferences/renderer_preferences.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/font_render_params.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/widget/desktop_aura/desktop_window_tree_host_linux.h"
#include "ui/views/widget/widget.h"

namespace {

// X11 windows are placed in pixels.
gfx::Rect ToPixels(const gfx::Rect& bounds) {
  return gfx::ScaleToEnclosingRect(bounds, display::Screen::Get()
                                               ->GetDisplayMatching(bounds)
                                               .device_scale_factor());
}

}  // namespace

// static
std::unique_ptr<CefNativeHostWindow> CefNativeHostWindow::Create(
    const CefWindowInfo& info) {
  return base::WrapUnique(new CefNativeHostWindow(info));
}

CefNativeHostWindow::CefNativeHostWindow(const CefWindowInfo& info)
    : info_(info) {}

CefNativeHostWindow::~CefNativeHostWindow() = default;

bool CefNativeHostWindow::CreateHostWindow(
    CefBrowserHostBase* browser,
    content::WebContents* web_contents,
    SkColor background_color,
    base::RepeatingClosure on_bounds_changed) {
  DCHECK(!widget_);
  DCHECK(!x11_window_);
  web_contents_ = web_contents;

  if (info_.bounds.width == 0) {
    info_.bounds.width = 800;
  }
  if (info_.bounds.height == 0) {
    info_.bounds.height = 600;
  }
  const gfx::Rect rect(info_.bounds.x, info_.bounds.y, info_.bounds.width,
                       info_.bounds.height);

  // Create a new window object. It will delete itself when the associated X11
  // window is destroyed.
  x11_window_ =
      new CefWindowX11(browser,
                       info_.parent_window == kNullWindowHandle
                           ? x11::Window::None
                           : static_cast<x11::Window>(info_.parent_window),
                       ToPixels(rect),
                       CefString(&info_.window_name).ToString());
  DCHECK_NE(x11_window_->xwindow(), x11::Window::None);
  info_.window = static_cast<cef_window_handle_t>(x11_window_->xwindow());

  // Released in BrowserDestroyed().
  created_ = true;
  browser->AddRef();

  auto* widget_delegate = new CefNativeWidgetDelegate(
      background_color, x11_window_->TopLevelAlwaysOnTop(),
      std::move(on_bounds_changed),
      base::BindOnce(&CefNativeHostWindow::WidgetDeleted,
                     weak_ptr_factory_.GetWeakPtr()));
  widget_delegate->Init(static_cast<gfx::AcceleratedWidget>(info_.window),
                        web_contents, gfx::Rect(gfx::Point(), rect.size()));
  widget_ = widget_delegate->GetWidget();
  widget_->Show();
  x11_window_->Show();

  // As an additional requirement on Linux, we must set the colors for the
  // render widgets in webkit.
  auto* prefs = web_contents->GetMutableRendererPrefs();
  prefs->focus_ring_color = SkColorSetARGB(255, 229, 151, 0);
  prefs->active_selection_bg_color = SkColorSetRGB(30, 144, 255);
  prefs->active_selection_fg_color = SK_ColorWHITE;
  prefs->inactive_selection_bg_color = SkColorSetRGB(200, 200, 200);
  prefs->inactive_selection_fg_color = SkColorSetRGB(50, 50, 50);

  static const gfx::FontRenderParams params(
      gfx::GetFontRenderParams(gfx::FontRenderParamsQuery(), nullptr));
  prefs->should_antialias_text = params.antialiasing;
  prefs->use_subpixel_positioning = params.subpixel_positioning;
  prefs->hinting = params.hinting;
  prefs->use_autohinter = params.autohinter;
  prefs->use_bitmaps = params.use_bitmaps;
  prefs->subpixel_rendering = params.subpixel_rendering;
  web_contents->SyncRendererPrefs();
  return true;
}

void CefNativeHostWindow::CloseHostWindow() {
  if (x11_window_) {
    x11_window_->Close();
  }
}

void CefNativeHostWindow::WebContentsDestroyed() {
  web_contents_ = nullptr;
}

void CefNativeHostWindow::BrowserDestroyed(CefBrowserHostBase* browser) {
  if (std::exchange(created_, false)) {
    browser->Release();
  }
}

views::Widget* CefNativeHostWindow::GetWidget() const {
  return widget_;
}

void CefNativeHostWindow::SetFocus(bool focus) {
  if (!focus) {
    return;
  }
  if (web_contents_) {
    // Give logical focus to the RenderWidgetHostViewAura in the views
    // hierarchy. This does not change the native keyboard focus.
    web_contents_->Focus();
  }
  if (x11_window_) {
    // Give native focus to the DesktopNativeWidgetAura for the root window.
    // Needs to be done via the ::Window so that keyboard focus is assigned
    // correctly.
    x11_window_->Focus();
  }
}

void CefNativeHostWindow::SetBounds(const gfx::Rect& bounds) {
  if (!x11_window_) {
    info_.bounds = {bounds.x(), bounds.y(), bounds.width(), bounds.height()};
    return;
  }
  x11_window_->SetBounds(ToPixels(bounds));
}

gfx::Point CefNativeHostWindow::GetScreenPoint(const gfx::Point& view,
                                               bool want_dip_coords) const {
  gfx::Point screen_point = view;
  if (!widget_ || !view_util::ConvertPointToScreen(
                      widget_->GetRootView(), &screen_point,
                      /*output_pixel_coords=*/!want_dip_coords)) {
    return view;
  }
  return screen_point;
}

bool CefNativeHostWindow::HandleKeyboardEvent(
    const input::NativeWebKeyboardEvent& event) {
  return false;
}

std::unique_ptr<CefJavaScriptDialogRunner>
CefNativeHostWindow::CreateJavaScriptDialogRunner() {
  return nullptr;
}

std::unique_ptr<CefMenuRunner> CefNativeHostWindow::CreateMenuRunner() {
  return base::WrapUnique<CefMenuRunner>(new CefMenuRunnerViewsAura);
}

void CefNativeHostWindow::UpdateScreenBounds() {
  views::DesktopWindowTreeHostLinux* tree_host =
      web_contents_ && x11_window_ ? x11_window_->GetHost() : nullptr;
  if (!tree_host) {
    return;
  }

  // Explicitly set the screen bounds so that WindowTreeHost::*Screen()
  // methods return the correct results.
  tree_host->set_screen_bounds(x11_window_->GetBoundsInScreen());

  // Send updated screen rectangle information to the renderer process so that
  // popups are displayed in the correct location.
  content::RenderWidgetHostImpl::From(
      web_contents_->GetRenderViewHost()->GetWidget())
      ->SendScreenRects();
}

void CefNativeHostWindow::SizeTo(int width, int height) {
  if (x11_window_) {
    x11_window_->SetBounds(
        gfx::Rect(x11_window_->bounds().origin(), gfx::Size(width, height)));
  }
}

void CefNativeHostWindow::WidgetDeleted() {
  widget_ = nullptr;
}
