// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SEARCH_ENGINES_DEFAULT_SEARCH_MANAGER_H_
#define COMPONENTS_SEARCH_ENGINES_DEFAULT_SEARCH_MANAGER_H_

#include "base/values.h"

namespace user_prefs {
class PrefRegistrySyncable;
}

class PrefValueMap;

// The preference that holds the default search engine, and its fields.
// DefaultSearchEngine reads it.
class DefaultSearchManager {
 public:
  static constexpr char kDefaultSearchProviderDataPrefName[] =
      "default_search_provider_data.template_url_data";

  static const char kID[];
  static const char kShortName[];
  static const char kKeyword[];
  static const char kPrepopulateID[];
  static const char kSyncGUID[];

  static const char kURL[];
  static const char kSuggestionsURL[];
  static const char kImageURL[];
  static const char kNewTabURL[];
  static const char kFaviconURL[];
  static const char kOriginatingURL[];

  static const char kSearchURLPostParams[];
  static const char kSuggestionsURLPostParams[];
  static const char kImageURLPostParams[];

  static const char kSafeForAutoReplace[];
  static const char kInputEncodings[];

  static const char kDateCreated[];
  static const char kLastModified[];

  static const char kUsageCount[];
  static const char kAlternateURLs[];
  static const char kPolicyOrigin[];
  static const char kDisabledByPolicy[];
  static const char kFeaturedByPolicy[];
  static const char kIsActive[];
  static const char kStarterPackId[];
  static const char kEnforcedByPolicy[];

  // Values of kPolicyOrigin.
  enum class PolicyOrigin {
    kNoPolicy = 0,
    kDefaultSearchProvider = 1,
    kSiteSearch = 2,
    kSearchAggregator = 3,
  };

  // Values of kIsActive.
  enum class ActiveStatus {
    kUnspecified = 0,
    kTrue = 1,
    kFalse = 2,
  };

  DefaultSearchManager() = delete;

  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

  // Saves the default search engine policy sets into the map provided.
  static void AddPrefValueToMap(base::DictValue value,
                                PrefValueMap* pref_value_map);
};

#endif  // COMPONENTS_SEARCH_ENGINES_DEFAULT_SEARCH_MANAGER_H_
