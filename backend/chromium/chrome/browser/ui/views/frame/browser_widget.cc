// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/frame/browser_widget.h"

#include <memory>
#include <utility>

#include "chrome/browser/ui/views/frame/system_menu_model_builder.h"
#include "ui/views/controls/menu/menu_runner.h"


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

