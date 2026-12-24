// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_THEMES_THEME_SERVICE_H_
#define CHROME_BROWSER_THEMES_THEME_SERVICE_H_

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/observer_list.h"
#include "build/build_config.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/system_theme.h"

class Profile;
class ThemeServiceObserver;

namespace user_prefs {
class PrefRegistrySyncable;
}

// Decides how the browser's own windows and dialogs are coloured: with the
// colour set by the BrowserThemeColor policy, else on Linux with the theme of
// the desktop toolkit, else with the built-in colours.
class ThemeService : public KeyedService {
 public:
  using ThemeSupplier = ui::ColorProviderKey::ThemeInitializerSupplier;

  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

#if BUILDFLAG(IS_LINUX)
  // The toolkit whose theme `profile` uses. kDefault for none.
  static ui::SystemTheme GetSystemThemeForProfile(const Profile* profile);
#endif

  explicit ThemeService(Profile* profile);
  ThemeService(const ThemeService&) = delete;
  ThemeService& operator=(const ThemeService&) = delete;
  ~ThemeService() override;

  // Null when the built-in colours are used.
  ThemeSupplier* GetThemeSupplier() const { return theme_supplier_.get(); }

  // Whether the colours come from the BrowserThemeColor policy.
  bool UsingPolicyTheme() const;

  // Whether the colours come from the desktop toolkit.
  bool UsingSystemTheme() const;

  void AddObserver(ThemeServiceObserver* observer);
  void RemoveObserver(ThemeServiceObserver* observer);

 private:
  // Picks the theme from the preferences.
  void UpdateThemeSupplier();

  void OnPolicyColorChanged();

  const raw_ptr<Profile> profile_;
  PrefChangeRegistrar pref_change_registrar_;
  scoped_refptr<ThemeSupplier> theme_supplier_;
  base::ObserverList<ThemeServiceObserver> observers_;
};

#endif  // CHROME_BROWSER_THEMES_THEME_SERVICE_H_
