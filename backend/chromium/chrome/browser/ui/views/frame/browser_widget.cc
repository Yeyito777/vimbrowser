// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/frame/browser_widget.h"

#include <memory>
#include <utility>

#include "base/command_line.h"
#include "base/containers/fixed_flat_map.h"
#include "base/debug/leak_annotations.h"
#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/metrics/user_metrics.h"
#include "build/build_config.h"
#include "chrome/browser/app_mode/app_mode_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/custom_theme_supplier.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window_state.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/views/frame/browser_frame_view.h"
#include "chrome/browser/ui/views/frame/browser_native_widget.h"
#include "chrome/browser/ui/views/frame/browser_native_widget_factory.h"
#include "chrome/browser/ui/views/frame/browser_root_view.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/immersive_mode_controller.h"
#include "chrome/browser/ui/views/frame/system_menu_model_builder.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/web_applications/app_browser_controller.h"
#include "chrome/common/chrome_features.h"
#include "chrome/common/chrome_switches.h"
#include "ui/base/hit_test.h"
#include "ui/base/mojom/menu_source_type.mojom-forward.h"
#include "ui/base/mojom/themes.mojom.h"
#include "ui/base/mojom/window_show_state.mojom.h"
#include "ui/color/color_provider_key.h"
#include "ui/events/event_handler.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/widget/native_widget.h"


#if BUILDFLAG(IS_LINUX)
#include "ui/linux/linux_ui.h"
#endif


// vimbrowser: gutted (anonymous-namespace helpers dropped).

////////////////////////////////////////////////////////////////////////////////
// BrowserWidget, public:

BrowserWidget::BrowserWidget() : BrowserWidget(nullptr) {}

// vimbrowser: gutted (BrowserWidget::BrowserWidget is never constructed).

void BrowserWidget::SetBrowserFrameView(BrowserFrameView* browser_frame_view) {}

void BrowserWidget::SetBrowserView(BrowserView* browser_view) {}

BrowserWidget::~BrowserWidget() {
  NOTREACHED();
}

void BrowserWidget::InitBrowserWidget() {}

BrowserFrameView* BrowserWidget::GetFrameView() const {
  return {};
}

bool BrowserWidget::ShouldSaveWindowPlacement() const {
  return {};
}

void BrowserWidget::GetWindowPlacement(
    gfx::Rect* bounds,
    ui::mojom::WindowShowState* show_state) const {}

content::KeyboardEventProcessingResult BrowserWidget::PreHandleKeyboardEvent(
    const input::NativeWebKeyboardEvent& event) {
  return {};
}

bool BrowserWidget::HandleKeyboardEvent(
    const input::NativeWebKeyboardEvent& event) {
  return {};
}

void BrowserWidget::UserChangedTheme(BrowserThemeChangeType theme_change_type) {}

///////////////////////////////////////////////////////////////////////////////
// BrowserWidget, views::Widget overrides:

views::internal::RootView* BrowserWidget::CreateRootView() {
  return {};
}

std::unique_ptr<views::FrameView> BrowserWidget::CreateFrameView() {
  return {};
}

bool BrowserWidget::GetAccelerator(int command_id,
                                   ui::Accelerator* accelerator) const {
  return {};
}

const ui::ThemeProvider* BrowserWidget::GetThemeProvider() const {
  return {};
}

ui::ColorProviderKey::ThemeInitializerSupplier* BrowserWidget::GetCustomTheme()
    const {
  return {};
}

void BrowserWidget::OnNativeWidgetWorkspaceChanged() {}

void BrowserWidget::OnNativeWidgetDestroyed() {}

void BrowserWidget::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& p,
    ui::mojom::MenuSourceType source_type) {}

bool BrowserWidget::IsMenuRunnerRunningForTesting() const {
  return {};
}

ui::MenuModel* BrowserWidget::GetSystemMenuModel() {
  return {};
}

void BrowserWidget::SetTabDragKind(TabDragKind tab_drag_kind) {}

void BrowserWidget::OnNativeThemeUpdated(ui::NativeTheme* observed_theme) {}

ui::ColorProviderKey BrowserWidget::GetColorProviderKey() const {
  return {};
}

void BrowserWidget::OnMenuClosed() {}

void BrowserWidget::SelectNativeTheme() {}

void BrowserWidget::OnTouchUiChanged() {}

bool BrowserWidget::RegenerateFrameOnThemeChange(
    BrowserThemeChangeType theme_change_type) {
  return {};
}

bool BrowserWidget::IsIncognitoBrowser() const {
  return {};
}

ThemeService* BrowserWidget::GetThemeService() const {
  return {};
}

