// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <memory>

#include "build/build_config.h"
#include "chrome/browser/ui/javascript_dialogs/chrome_app_modal_dialog_manager_delegate.h"
#include "chrome/browser/ui/javascript_dialogs/chrome_javascript_app_modal_dialog_view_factory.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/javascript_dialogs/app_modal_dialog_controller.h"
#include "components/javascript_dialogs/app_modal_dialog_manager.h"
#include "components/javascript_dialogs/views/app_modal_dialog_view_views.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "ui/display/screen.h"
#include "ui/gfx/native_ui_types.h"
#include "ui/views/widget/widget.h"

#if defined(USE_AURA)
#include "ui/aura/window.h"
#endif

namespace {

void AdjustWidgetBoundsIfOffscreen(views::Widget* widget) {
  gfx::Rect widget_bounds = widget->GetWindowBoundsInScreen();
  gfx::Rect screen_rect =
      display::Screen::Get()
          ->GetDisplayNearestPoint(widget_bounds.CenterPoint())
          .work_area();

  if (!screen_rect.Contains(widget_bounds)) {
    widget_bounds.AdjustToFit(screen_rect);
    widget->SetBounds(widget_bounds);
  }
}

javascript_dialogs::AppModalDialogView* CreateViewsJavaScriptDialog(
    javascript_dialogs::AppModalDialogController* controller) {
  auto* dialog = new javascript_dialogs::AppModalDialogViewViews(controller);
  controller->web_contents()->GetDelegate()->ActivateContents(
      controller->web_contents());
  gfx::NativeWindow parent_window =
      controller->web_contents()->GetTopLevelNativeWindow();
#if defined(USE_AURA)
  if (parent_window && !parent_window->GetRootWindow()) {
    // When we are part of a WebContents that isn't actually being displayed
    // on the screen, we can't actually attach to it.
    parent_window = nullptr;
  }
#endif
  views::Widget* widget =
      constrained_window::CreateBrowserModalDialogViews(dialog, parent_window);
  AdjustWidgetBoundsIfOffscreen(widget);
  return dialog;
}

}  // namespace

void InstallChromeJavaScriptAppModalDialogViewFactory() {
  javascript_dialogs::AppModalDialogManager::GetInstance()
      ->SetNativeDialogFactory(
          base::BindRepeating(&CreateViewsJavaScriptDialog));
}

void SetChromeAppModalDialogManagerDelegate() {
  javascript_dialogs::AppModalDialogManager::GetInstance()->SetDelegate(
      std::make_unique<ChromeAppModalDialogManagerDelegate>());
}
