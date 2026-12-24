// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SEARCH_ENGINES_ENTERPRISE_ENTERPRISE_SEARCH_MANAGER_H_
#define COMPONENTS_SEARCH_ENGINES_ENTERPRISE_ENTERPRISE_SEARCH_MANAGER_H_

namespace user_prefs {
class PrefRegistrySyncable;
}

// The preferences the site search and search aggregator policies set.
class EnterpriseSearchManager {
 public:
  static const char kSiteSearchSettingsPrefName[];
  static const char kSiteSearchSettingsOverriddenKeywordsPrefName[];
  static const char kEnterpriseSearchAggregatorSettingsPrefName[];
  static const char
      kEnterpriseSearchAggregatorSettingsRequireShortcutPrefName[];

  EnterpriseSearchManager() = delete;

  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);
};

#endif  // COMPONENTS_SEARCH_ENGINES_ENTERPRISE_ENTERPRISE_SEARCH_MANAGER_H_
