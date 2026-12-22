// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/sync_preferences/common_syncable_prefs_database.h"

#include <string_view>

#include "base/containers/fixed_flat_map.h"
#include "build/build_config.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/browsing_data/core/pref_names.h"
#include "components/commerce/core/pref_names.h"
#include "components/content_settings/core/common/pref_names.h"
#include "components/language/core/browser/pref_names.h"
#include "components/metrics/metrics_pref_names.h"
#include "components/ntp_tiles/pref_names.h"
#include "components/omnibox/browser/omnibox_prefs.h"
#include "components/safe_browsing/core/common/safe_browsing_prefs.h"
#include "components/saved_tab_groups/public/pref_names.h"
#include "components/sharing_message/pref_names.h"
#include "components/sync_preferences/cross_device_pref_tracker/prefs/cross_device_pref_names.h"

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
        {commerce::kPriceEmailNotificationsEnabled,
         {AccountPrefAccess::kStandard}},
        {language::prefs::kAcceptLanguages, {AccountPrefAccess::kStandard}},
        {language::prefs::kSelectedLanguages, {AccountPrefAccess::kStandard}},
        {ntp_tiles::prefs::kCustomLinksInitialized,
         {AccountPrefAccess::kStandard}},
        {ntp_tiles::prefs::kCustomLinksList,
         {AccountPrefAccess::kRequiresHistory}},
        {omnibox::kKeywordSpaceTriggeringEnabled,
         {AccountPrefAccess::kStandard}},
        {omnibox::kShowGoogleLensShortcut, {AccountPrefAccess::kStandard}},
        {prefs::kAccountTailoredSecurityUpdateTimestamp,
         {AccountPrefAccess::kRequiresPreferencesForPriority}},
        {prefs::kCookieControlsMode, {AccountPrefAccess::kStandard}},
        {prefs::kCrossDeviceCrossPlatformPromosIOS16thActiveDay,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kCrossDeviceMagicStackHomeModuleEnabled,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kCrossDeviceMostVisitedHomeModuleEnabled,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kCrossDeviceOmniboxIsInBottomPosition,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kCrossDevicePriceTrackingHomeModuleEnabled,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kCrossDeviceSafetyCheckHomeModuleEnabled,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kCrossDeviceTabResumptionHomeModuleEnabled,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kCrossDeviceTipsHomeModuleEnabled,
         {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
        {prefs::kSafeBrowsingEnabled, {AccountPrefAccess::kStandard}},
        {tab_groups::prefs::kAutoPinNewTabGroups,
         {AccountPrefAccess::kStandard}},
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
        {omnibox::kShowAiModeOmniboxButton, {AccountPrefAccess::kStandard}},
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
