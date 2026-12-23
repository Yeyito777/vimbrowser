// Copyright 2024 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_VIEWS_WIDGET_H_
#define CEF_LIBCEF_BROWSER_VIEWS_WIDGET_H_
#pragma once

#include <map>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/themes/theme_service_observer.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/color_provider_manager.h"
#include "ui/views/widget/widget.h"

class CefWindowView;
class Profile;

// Widget specialization to implement theme support. The global NativeTheme
// (native/OS theme) will be used unless this Widget contains a BrowserView, in
// which case a Chrome theme associated with the BrowserView's Profile will be
// used.
//
// Theme support works as follows:
// - OnNativeThemeUpdated is called when the NativeTheme associated with this
//   Widget changes. For example, when switching the OS appearance between light
//   and dark mode.
// - OnAfterNativeThemeUpdated is called once every Widget has handled a change
//   to any NativeTheme. Chromium creates multiple NativeTheme objects but each
//   Widget only observes the one returned via Widget::GetNativeTheme. If some
//   other NativeTheme reset the global ColorProviderManager cache then this
//   Widget did not get an OnNativeThemeUpdated call after the reset, and must
//   reapply global color overrides here.
// - OnThemeChanged is called when the client changes the Chrome theme
//   explicitly by calling CefRequestContext::SetChromeColorScheme.
// - GetThemeProvider, GetCustomTheme and GetColorProviderKey return objects
//   that are used internally to apply the current theme.
//
// Callers should use view_util methods (e.g. GetColor, ShouldUseDarkTheme, etc)
// instead of calling theme-related Widget methods directly.
class CefWidget : public views::Widget,
                  public ui::ColorProviderManagerObserver,
                  public ThemeServiceObserver {
 public:
  explicit CefWidget(CefWindowView* window_view);
  ~CefWidget() override;

  CefWidget(const CefWidget&) = delete;
  CefWidget& operator=(const CefWidget&) = delete;

  // Returns the CefWidget for |widget|, which must be Views-hosted.
  static CefWidget* GetForWidget(views::Widget* widget);

  // Called from CefWindowView::CreateWidget after Widget::Init. There will be
  // no theme-related callbacks prior to this method being called.
  void Initialized();

  // Returns true if Initialized() has been called.
  bool IsInitialized() const { return initialized_; }

  // Track all Profiles associated with this Widget. Called from
  // CefBrowserViewImpl::AddedToWidget and DisassociateFromWidget.
  void AddAssociatedProfile(Profile* profile);
  void RemoveAssociatedProfile(Profile* profile);

  // Returns the Profile that will be used for Chrome theme purposes. A Widget
  // supports multiple BrowserViews, and those BrowserViews may have different
  // Profiles. If there are multiple Profiles we return an arbitrary one. The
  // returned Profile will remain consistent until the set of associated
  // Profiles changes.
  Profile* GetThemeProfile() const;

  // views::Widget methods:
  const ui::ThemeProvider* GetThemeProvider() const override;
  ui::ColorProviderKey::ThemeInitializerSupplier* GetCustomTheme()
      const override;

  // NativeWidgetDelegate methods:
  void OnNativeWidgetDestroyed() override;

  // ui::NativeThemeObserver methods:
  void OnNativeThemeUpdated(ui::NativeTheme* observed_theme) override;
  ui::ColorProviderKey GetColorProviderKey() const override;

  // ThemeServiceObserver methods:
  void OnThemeChanged() override;

 private:
  void NotifyThemeColorsChanged(bool chrome_theme, bool call_theme_changed);

  // Select a native theme that is appropriate for the current context. This is
  // currently only needed for Linux to switch between the regular NativeTheme
  // and the GTK NativeTheme instance.
  void SelectNativeTheme();

  // ui::ColorProviderManagerObserver methods:
  void OnColorProviderCacheReset() override;
  void OnAfterNativeThemeUpdated() override;

  raw_ptr<CefWindowView> window_view_;

  bool initialized_ = false;

  // True if OnNativeThemeUpdated was called since the last cache reset.
  bool got_theme_updated_ = false;

  // Map of Profile* to count.
  std::map<raw_ptr<Profile>, size_t> associated_profiles_;

  base::ScopedObservation<ui::ColorProviderManager,
                          ui::ColorProviderManagerObserver>
      color_provider_observation_{this};

  base::WeakPtrFactory<CefWidget> weak_ptr_factory_{this};
};

#endif  // CEF_LIBCEF_BROWSER_VIEWS_WIDGET_H_
