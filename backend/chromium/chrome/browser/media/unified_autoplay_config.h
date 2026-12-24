// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_MEDIA_UNIFIED_AUTOPLAY_CONFIG_H_
#define CHROME_BROWSER_MEDIA_UNIFIED_AUTOPLAY_CONFIG_H_

class Profile;

namespace user_prefs {
class PrefRegistrySyncable;
}  // namespace user_prefs

class UnifiedAutoplayConfig {
 public:
  UnifiedAutoplayConfig() = delete;
  UnifiedAutoplayConfig(const UnifiedAutoplayConfig&) = delete;
  UnifiedAutoplayConfig& operator=(const UnifiedAutoplayConfig&) = delete;

  // Register profile prefs in the pref registry.
  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable*);
};

#endif  // CHROME_BROWSER_MEDIA_UNIFIED_AUTOPLAY_CONFIG_H_
