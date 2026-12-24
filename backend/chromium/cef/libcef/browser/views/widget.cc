// Copyright 2024 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#include "cef/libcef/browser/views/widget.h"

#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/browser/views/view_util.h"
#include "cef/libcef/browser/views/window_impl.h"
#include "cef/libcef/browser/views/window_view.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "ui/native_theme/native_theme.h"

#if BUILDFLAG(IS_LINUX)
#include "ui/linux/linux_ui.h"
#endif

CefWidget::CefWidget(CefWindowView* window_view)
    : window_view_(window_view) {
  color_provider_observation_.Observe(&ui::ColorProviderManager::Get());
}

CefWidget::~CefWidget() {
  DCHECK(associated_profiles_.empty());
}

// static
CefWidget* CefWidget::GetForWidget(views::Widget* widget) {
  auto window = view_util::GetWindowFor(widget);
  if (!window || !static_cast<CefWindowImpl*>(window.get())->root_view()) {
    return nullptr;
  }
  // If |widget| is an overlay, use the host Widget.
  if (auto* host_view = view_util::GetHostView(widget)) {
    widget = host_view->GetWidget();
  }
  return static_cast<CefWidget*>(widget);
}

void CefWidget::Initialized() {
  initialized_ = true;

  // Based on BrowserWidget::InitBrowserFrame.
  // This is the first call that will trigger theme-related client callbacks.
#if BUILDFLAG(IS_LINUX)
  // Calls ThemeChanged() or OnNativeThemeUpdated().
  SelectNativeTheme();
#else
  // Calls ThemeChanged().
  SetNativeTheme(ui::NativeTheme::GetInstanceForNativeUi());
#endif
}

void CefWidget::AddAssociatedProfile(Profile* profile) {
  DCHECK(profile);
  auto it = associated_profiles_.find(profile);
  if (it != associated_profiles_.end()) {
    // Another instance of a known Profile.
    (it->second)++;
    return;
  }

  auto* current_profile = GetThemeProfile();

  associated_profiles_.insert(std::make_pair(profile, 1));

  if (auto* theme_service = ThemeServiceFactory::GetForProfile(profile)) {
    theme_service->AddObserver(this);
  }

  auto* new_profile = GetThemeProfile();
  if (new_profile != current_profile) {
    // Switching to a different theme.
    NotifyThemeColorsChanged(/*chrome_theme=*/!!new_profile,
                             /*call_theme_changed=*/true);
  }
}

void CefWidget::RemoveAssociatedProfile(Profile* profile) {
  DCHECK(profile);
  auto it = associated_profiles_.find(profile);
  if (it == associated_profiles_.end()) {
    DCHECK(false);  // Not reached.
    return;
  }
  if (--(it->second) > 0) {
    // More instances of the Profile exist.
    return;
  }

  auto* current_profile = GetThemeProfile();

  associated_profiles_.erase(it);

  if (auto* theme_service = ThemeServiceFactory::GetForProfile(profile)) {
    theme_service->RemoveObserver(this);
  }

  auto* new_profile = GetThemeProfile();
  if (new_profile != current_profile) {
    // Switching to a different theme.
    NotifyThemeColorsChanged(/*chrome_theme=*/!!new_profile,
                             /*call_theme_changed=*/true);
  }
}

Profile* CefWidget::GetThemeProfile() const {
  if (!associated_profiles_.empty()) {
    return associated_profiles_.begin()->first;
  }
  return nullptr;
}

ui::ColorProviderKey::ThemeInitializerSupplier* CefWidget::GetCustomTheme()
    const {
  auto* profile = GetThemeProfile();
  if (!profile) {
    return Widget::GetCustomTheme();
  }

  // Based on BrowserWidget::GetCustomTheme.
  return ThemeServiceFactory::GetForProfile(profile)->GetThemeSupplier();
}

void CefWidget::OnNativeWidgetDestroyed() {
  window_view_ = nullptr;
  views::Widget::OnNativeWidgetDestroyed();
}

void CefWidget::OnNativeThemeUpdated(ui::NativeTheme* observed_theme) {
  // TODO: Reduce the frequency of this callback on Windows/Linux.
  // See https://issues.chromium.org/issues/40280130#comment7

  got_theme_updated_ = true;

  // Native/OS theme changed.
  NotifyThemeColorsChanged(/*chrome_theme=*/false,
                           /*call_theme_changed=*/false);

  // Calls ThemeChanged().
  Widget::OnNativeThemeUpdated(observed_theme);
}

ui::ColorProviderKey CefWidget::GetColorProviderKey() const {
  auto key = Widget::GetColorProviderKey();
  auto* profile = GetThemeProfile();
  if (!profile) {
    return key;
  }

  // Based on BrowserWidget::GetColorProviderKey.
  const auto* theme_service = ThemeServiceFactory::GetForProfile(profile);
  CHECK(theme_service);

  if (theme_service->UsingPolicyTheme()) {
    // The policy's colors are added by the custom theme, over a palette without
    // a hue of its own.
    key.user_color = SK_ColorTRANSPARENT;
    key.user_color_source = ui::ColorProviderKey::UserColorSource::kAccent;
  } else {
    key.user_color_source = ui::ColorProviderKey::UserColorSource::kBaseline;
  }

  // frame_type.
  key.frame_type = ui::ColorProviderKey::FrameType::kNative;

  return key;
}

void CefWidget::OnThemeChanged() {
  // When the Chrome theme changes, the NativeTheme may also change.
  SelectNativeTheme();

  NotifyThemeColorsChanged(/*chrome_theme=*/true, /*call_theme_changed=*/true);
}

void CefWidget::NotifyThemeColorsChanged(bool chrome_theme,
                                         bool call_theme_changed) {
  if (window_view_) {
    window_view_->OnThemeColorsChanged(chrome_theme);
    if (call_theme_changed) {
      // Call ThemeChanged() asynchronously to avoid possible reentrancy.
      CEF_POST_TASK(TID_UI, base::BindOnce(&CefWidget::ThemeChanged,
                                           weak_ptr_factory_.GetWeakPtr()));
    }
  }
}

void CefWidget::SelectNativeTheme() {
  // Based on BrowserWidget::SelectNativeTheme.
#if BUILDFLAG(IS_LINUX)
  ui::NativeTheme* native_theme = ui::NativeTheme::GetInstanceForNativeUi();

  // Always use the NativeTheme for forced color modes.
  if (ui::NativeTheme::IsForcedDarkMode() ||
      ui::NativeTheme::IsForcedLightMode()) {
    SetNativeTheme(native_theme);
    return;
  }

  const auto* linux_ui_theme =
      ui::LinuxUiTheme::GetForWindow(GetNativeWindow());
  SetNativeTheme(linux_ui_theme ? linux_ui_theme->GetNativeTheme()
                                : native_theme);
#endif
}

void CefWidget::OnColorProviderCacheReset() {
  // May be followed by a call to OnNativeThemeUpdated.
  got_theme_updated_ = false;
}

void CefWidget::OnAfterNativeThemeUpdated() {
  // Ignore calls during Widget::Init().
  if (got_theme_updated_ || !initialized_) {
    return;
  }

  NotifyThemeColorsChanged(/*chrome_theme=*/false,
                           /*call_theme_changed=*/true);
}
