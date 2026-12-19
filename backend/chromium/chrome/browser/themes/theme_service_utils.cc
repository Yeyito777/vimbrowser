// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/themes/theme_service_utils.h"

#include <optional>

#include "base/values.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "third_party/skia/include/core/SkColor.h"

bool CurrentThemeIsGrayscale(const PrefService* pref_service) {
  return pref_service->GetBoolean(prefs::kGrayscaleThemeEnabled);
}

std::optional<SkColor> CurrentThemeUserColor(const PrefService* pref_service) {
  const SkColor user_color = pref_service->GetInteger(prefs::kUserColor);
  return user_color == SK_ColorTRANSPARENT ? std::nullopt
                                           : std::make_optional(user_color);
}

void MigrateSyncingThemePrefsToNonSyncingIfNeeded(PrefService* prefs) {
  if (!prefs->FindPreference(prefs::kSyncingThemePrefsMigratedToNonSyncing) ||
      prefs->GetBoolean(prefs::kSyncingThemePrefsMigratedToNonSyncing)) {
    return;
  }
  static constexpr struct {
    const char* old_name;
    const char* new_name;
  } kThemePrefs[] = {
      {prefs::kDeprecatedBrowserColorSchemeDoNotUse,
       prefs::kBrowserColorScheme},
      {prefs::kDeprecatedUserColorDoNotUse, prefs::kUserColor},
      {prefs::kDeprecatedBrowserColorVariantDoNotUse,
       prefs::kBrowserColorVariant},
      {prefs::kDeprecatedGrayscaleThemeEnabledDoNotUse,
       prefs::kGrayscaleThemeEnabled},
      {prefs::kDeprecatedNtpCustomBackgroundDictDoNotUse,
       prefs::kNtpCustomBackgroundDict},
  };
  for (const auto& [old_name, new_name] : kThemePrefs) {
    if (const auto* value = prefs->GetUserPrefValue(old_name);
        value && prefs->FindPreference(new_name)) {
      prefs->Set(new_name, value->Clone());
    }
  }
  prefs->SetBoolean(prefs::kSyncingThemePrefsMigratedToNonSyncing, true);
}
