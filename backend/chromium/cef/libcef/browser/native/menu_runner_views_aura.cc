// Copyright 2014 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#include "cef/libcef/browser/native/menu_runner_views_aura.h"

#include <memory>

#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/menu_model_impl.h"
#include "content/public/browser/context_menu_params.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/gfx/geometry/point.h"

CefMenuRunnerViewsAura::CefMenuRunnerViewsAura() = default;

bool CefMenuRunnerViewsAura::RunContextMenu(
    CefBrowserHostBase* browser,
    CefMenuModelImpl* model,
    const content::ContextMenuParams& params) {
  views::Widget* widget = browser->GetWindowWidget();
  menu_ = std::make_unique<views::MenuRunner>(model->model(),
                                              views::MenuRunner::CONTEXT_MENU);

  gfx::Point screen_point = browser->GetScreenPoint(
      gfx::Point(params.x, params.y), /*want_dip_coords=*/true);

  // The menu ignores the release of the button that opened it, but only if it
  // knows where that button went down. DevTools' menus have no source type.
  menu_->RunMenuAt(widget, gfx::Rect(screen_point, gfx::Size()),
                   views::MenuAnchorPosition::kTopRight,
                   ui::mojom::MenuSourceType::kMouse);

  return true;
}

void CefMenuRunnerViewsAura::CancelContextMenu() {
  if (menu_) {
    menu_->Cancel();
  }
}

bool CefMenuRunnerViewsAura::FormatLabel(std::u16string& label) {
  // Remove the accelerator indicator (&) from label strings.
  const std::u16string::value_type replace[] = {u'&', 0};
  return base::ReplaceChars(label, replace, std::u16string(), &label);
}
