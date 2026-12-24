// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/sync_preferences/common_syncable_prefs_database.h"

#include <string_view>

#include "base/containers/fixed_flat_map.h"
#include "build/build_config.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/browsing_data/core/pref_names.h"
#include "components/content_settings/core/common/pref_names.h"
#include "components/language/core/browser/pref_names.h"
#include "components/metrics/metrics_pref_names.h"
#include "components/omnibox/browser/omnibox_prefs.h"
#include "components/safe_browsing/core/common/safe_browsing_prefs.h"
#include "components/saved_tab_groups/public/pref_names.h"
#include "components/sharing_message/pref_names.h"

namespace sync_preferences {

namespace {
constexpr auto kCommonSyncablePrefsAllowlist =
    base::MakeFixedFlatMap<std::string_view, SyncablePrefMetadata>({
        {bookmarks::prefs::kShowAppsShortcutInBookmarkBar,
         {AccountPrefAccess::kStandard}},
        {bookmarks::prefs::kShowTabGroupsInBookmarkBar,
         {AccountPrefAccess::kStandard}},
        {bookmarks::prefs::kShowBookmarkBar, {AccountPrefAccess::kStandard}},
        {bookmarks::prefs::kShowManagedBookmarksInBookmarkBar,
         {AccountPrefAccess::kStandard}},
        {browsing_data::prefs::kLastClearBrowsingDataTime,
         {AccountPrefAccess::kStandard}},
        {language::prefs::kAcceptLanguages, {AccountPrefAccess::kStandard}},
        {language::prefs::kSelectedLanguages, {AccountPrefAccess::kStandard}},
        {prefs::kCookieControlsMode, {AccountPrefAccess::kStandard}},
        {prefs::kSafeBrowsingEnabled, {AccountPrefAccess::kStandard}},
        {kSyncablePrefForTesting, {AccountPrefAccess::kStandard}},
        {kSyncableMergeableDictPrefForTesting,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {kSyncableMergeableListPrefForTesting,
         {AccountPrefAccess::kStandard,
          MergeBehavior::kMergeableListWithRewriteOnUpdate}},
        {kSyncableHistorySensitiveListPrefForTesting,
         {AccountPrefAccess::kRequiresHistory}},
        {tab_groups::prefs::kSyncableTabGroups, {AccountPrefAccess::kStandard}},
        {prefs::kSafeBrowsingEnhanced, {AccountPrefAccess::kStandard}},
        {kSyncablePriorityPrefForTesting,
         {AccountPrefAccess::kRequiresPreferencesForPriority}},
        {kSyncableAlwaysSyncingPriorityPrefForTesting,
         {AccountPrefAccess::kStandard}},
        {omnibox::kShowSearchTools, {AccountPrefAccess::kStandard}},
    });

}  // namespace

std::optional<SyncablePrefMetadata>
CommonSyncablePrefsDatabase::GetSyncablePrefMetadata(
    std::string_view pref_name) const {
  const auto it = kCommonSyncablePrefsAllowlist.find(pref_name);
  if (it == kCommonSyncablePrefsAllowlist.end()) {
    return std::nullopt;
  }
  return it->second;
}

std::map<std::string_view, SyncablePrefMetadata>
CommonSyncablePrefsDatabase::GetAllSyncablePrefsForTest() const {
  return {kCommonSyncablePrefsAllowlist.begin(),
          kCommonSyncablePrefsAllowlist.end()};
}

}  // namespace sync_preferences
