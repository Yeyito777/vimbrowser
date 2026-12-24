// Copyright 2016 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#include "cef/libcef/browser/views/menu_runner_views.h"

#include "base/strings/string_util.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/menu_model_impl.h"
#include "cef/libcef/browser/views/browser_view_impl.h"
#include "cef/libcef/browser/views/view_util.h"
#include "cef/libcef/browser/views/window_impl.h"
#include "content/public/browser/context_menu_params.h"

namespace {

CefRefPtr<CefWindow> GetWindow(CefBrowserViewImpl* browser_view) {
  auto* view = browser_view->root_view();
  return view ? view_util::GetWindowFor(view->GetWidget()) : nullptr;
}

}  // namespace

CefMenuRunnerViews::CefMenuRunnerViews(CefBrowserViewImpl* browser_view)
    : browser_view_(browser_view) {}

bool CefMenuRunnerViews::RunContextMenu(
    CefBrowserHostBase* browser,
    CefMenuModelImpl* model,
    const content::ContextMenuParams& params) {
  CefRefPtr<CefWindow> window = GetWindow(browser_view_);
  if (!window) {
    return false;
  }

  CefPoint screen_point(params.x, params.y);
  browser_view_->ConvertPointToScreen(screen_point);

  static_cast<CefWindowImpl*>(window.get())
      ->ShowMenu(model, gfx::Point(screen_point.x, screen_point.y));
  return true;
}

void CefMenuRunnerViews::CancelContextMenu() {
  CefRefPtr<CefWindow> window = GetWindow(browser_view_);
  if (window) {
    static_cast<CefWindowImpl*>(window.get())->CancelMenu();
  }
}

bool CefMenuRunnerViews::FormatLabel(std::u16string& label) {
  // Remove the accelerator indicator (&) from label strings.
  const std::u16string::value_type replace[] = {L'&', 0};
  return base::ReplaceChars(label, replace, std::u16string(), &label);
}
