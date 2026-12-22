// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/prefs/chrome_syncable_prefs_database.h"

#include <string_view>

#include "base/containers/fixed_flat_map.h"
#include "build/build_config.h"
#include "chrome/browser/accessibility/tree_fixing/pref_names.h"
#include "chrome/browser/subscription_eligibility/subscription_eligibility_prefs.h"
#include "chrome/browser/ui/read_anything/read_anything_prefs.h"
#include "chrome/browser/ui/toolbar/toolbar_pref_names.h"
#include "chrome/common/pref_names.h"
#include "components/language/core/browser/pref_names.h"
#include "components/live_caption/pref_names.h"
#include "components/performance_manager/public/user_tuning/prefs.h"
#include "components/privacy_sandbox/privacy_sandbox_prefs.h"
#include "components/sync_preferences/syncable_prefs_database.h"

namespace browser_sync {
namespace {
using sync_preferences::AccountPrefAccess;
using sync_preferences::MergeBehavior;

constexpr auto kChromeSyncablePrefsAllowlist = base::MakeFixedFlatMap<
    std::string_view,
    sync_preferences::SyncablePrefMetadata>({
    {prefs::kAccessibilityReadAnythingFontName, {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingFontScale,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingColorInfo,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingLineSpacing,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingLetterSpacing,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingVoiceName,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingSpeechRate,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingHighlightGranularity,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingLinksEnabled,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingImagesEnabled,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingLanguagesEnabled,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingOmniboxChipIgnoredCount,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingLineFocus,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityReadAnythingLastNonDisabledLineFocus,
     {AccountPrefAccess::kStandard}},
    {prefs::kLensRegionSearchEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kHatsSurveyMetadata, {AccountPrefAccess::kStandard}},
    {prefs::kHomePage, {AccountPrefAccess::kStandard}},
    {prefs::kHomePageIsNewTabPage, {AccountPrefAccess::kStandard}},
    {prefs::kDeprecatedNtpCustomBackgroundDictDoNotUse,
     {AccountPrefAccess::kStandard}},
    {prefs::kLiveCaptionBubbleExpanded, {AccountPrefAccess::kStandard}},
    {prefs::kLiveCaptionEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kLiveCaptionLanguageCode, {AccountPrefAccess::kStandard}},
    {prefs::kLiveCaptionMediaFoundationRendererErrorSilenced,
     {AccountPrefAccess::kStandard}},
    {prefs::kLiveCaptionMaskOffensiveWords, {AccountPrefAccess::kStandard}},
    {prefs::kShowHomeButton, {AccountPrefAccess::kStandard}},
    {prefs::kShowForwardButton, {AccountPrefAccess::kStandard}},
    {prefs::kPinSplitTabButton, {AccountPrefAccess::kStandard}},
    {prefs::kSplitViewDragAndDropEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kPinnedActions,
     {AccountPrefAccess::kStandard,
      MergeBehavior::kMergeableListWithRewriteOnUpdate}},
    {prefs::kPinnedSearchCompanionMigrationComplete,
     {AccountPrefAccess::kStandard}},
    {prefs::kPinnedChromeLabsMigrationComplete, {AccountPrefAccess::kStandard}},
    {prefs::kPinnedCastMigrationComplete, {AccountPrefAccess::kStandard}},
    {prefs::kTabSearchMigrationComplete, {AccountPrefAccess::kStandard}},
    {prefs::kProjectsPanelEntrypointEnabled, {AccountPrefAccess::kStandard}},
#if BUILDFLAG(IS_MAC)
    {prefs::kShowFullscreenToolbar, {AccountPrefAccess::kStandard}},
    {prefs::kAllowJavascriptAppleEvents, {AccountPrefAccess::kStandard}},
#endif
    {performance_manager::user_tuning::prefs::kTabDiscardingExceptions,
     {AccountPrefAccess::kRequiresHistory}},
    {performance_manager::user_tuning::prefs::kTabDiscardingExceptionsWithTime,
     {AccountPrefAccess::kRequiresHistory}},
    {prefs::kAccessibilityImageLabelsEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityImageLabelsOptInAccepted,
     {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityAXTreeFixingEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kAccessibilityMainNodeAnnotationsEnabled,
     {AccountPrefAccess::kStandard}},
    {prefs::kDeprecatedBrowserColorSchemeDoNotUse,
     {AccountPrefAccess::kStandard}},
    {prefs::kDeprecatedBrowserColorVariantDoNotUse,
     {AccountPrefAccess::kStandard}},
    {prefs::kDefaultCharset, {AccountPrefAccess::kStandard}},
    {prefs::kDevToolsSyncPreferences, {AccountPrefAccess::kStandard}},
    {prefs::kDevToolsSyncedPreferencesSyncEnabled,
     {AccountPrefAccess::kStandard}},
    {prefs::kEnableDoNotTrack, {AccountPrefAccess::kStandard}},
    {prefs::kExtensionCommands, {AccountPrefAccess::kStandard}},
    {prefs::kExtensionsUIDeveloperMode, {AccountPrefAccess::kStandard}},
    {prefs::kDeprecatedGrayscaleThemeEnabledDoNotUse,
     {AccountPrefAccess::kStandard}},
    {prefs::kHttpsOnlyModeEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kNetworkEasterEggHighScore,
     {AccountPrefAccess::kStandard, MergeBehavior::kMaximumInteger}},
    {prefs::kNetworkPredictionOptions, {AccountPrefAccess::kStandard}},
    {prefs::kNetworkQualities, {AccountPrefAccess::kStandard}},
    {prefs::kPerformanceTracingEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kPluginsAlwaysOpenPdfExternally, {AccountPrefAccess::kStandard}},
    {prefs::kPrivacySandboxRelatedWebsiteSetsEnabled,
     {AccountPrefAccess::kStandard}},
    {prefs::kPromptForDownload, {AccountPrefAccess::kStandard}},
    {prefs::kProtectedContentDefault, {AccountPrefAccess::kStandard}},
    {prefs::kRestoreOnStartup, {AccountPrefAccess::kRequiresHistory}},
    {prefs::kSearchSuggestEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kURLsToRestoreOnStartup,
     {AccountPrefAccess::kRequiresHistory,
      MergeBehavior::kMergeableListWithRewriteOnUpdate}},
    {prefs::kDeprecatedUserColorDoNotUse, {AccountPrefAccess::kStandard}},
    // The following prefs are constructed from a prefix in
    // website_settings_info and are registered in
    // content_settings_registry.
    {"profile.content_settings.exceptions.anti_abuse",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.automatic_downloads",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.cookies",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.get_display_media_set_select_all_"
     "screens",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.images",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.javascript",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.local_fonts",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.mouselock",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.popups",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.tracking_protection",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.exceptions.window_placement",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.anti_abuse",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.automatic_downloads",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.cookies",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.get_display_media_set_"
     "select_all_screens",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.images",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.javascript",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.local_fonts",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.mouselock",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.popups",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.tracking_protection",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.content_settings.partitioned_exceptions.window_placement",
     {AccountPrefAccess::kRequiresHistory, MergeBehavior::kMergeableDict}},
    {"profile.default_content_setting_values.anti_abuse",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.automatic_downloads",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.cookies",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.get_display_media_set_select_"
     "all_screens",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.images",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.javascript",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.local_fonts",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.mouselock",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.popups",
     {AccountPrefAccess::kStandard}},
    {"profile.default_content_setting_values.tracking_protection",
     {AccountPrefAccess::kStandard, MergeBehavior::kMergeableDict}},
    {"profile.default_content_setting_values.window_placement",
     {AccountPrefAccess::kStandard}},
    // This is not exposed in a header.
    // TODO(crbug.com/40896017): Declare this in the corresponding header.
    {"webauthn.cablev2_pairings", {AccountPrefAccess::kStandard}},
    {prefs::kBlockAll3pcToggleEnabled, {AccountPrefAccess::kStandard}},
    {prefs::kHttpsFirstModeIncognito, {AccountPrefAccess::kStandard}},
    {prefs::kHttpsFirstBalancedMode, {AccountPrefAccess::kStandard}},
    {subscription_eligibility::prefs::kAiSubscriptionTier,
     {AccountPrefAccess::kStandard}},
});

}  // namespace

std::optional<sync_preferences::SyncablePrefMetadata>
ChromeSyncablePrefsDatabase::GetSyncablePrefMetadata(
    std::string_view pref_name) const {
  const auto it = kChromeSyncablePrefsAllowlist.find(pref_name);
  if (it != kChromeSyncablePrefsAllowlist.end()) {
    DCHECK(!common_syncable_prefs_database_.GetSyncablePrefMetadata(pref_name)
                .has_value());
    return it->second;
  }
  // Check in `common_syncable_prefs_database_`.
  return common_syncable_prefs_database_.GetSyncablePrefMetadata(pref_name);
}

std::map<std::string_view, sync_preferences::SyncablePrefMetadata>
ChromeSyncablePrefsDatabase::GetAllSyncablePrefsForTest() const {
  std::map<std::string_view, sync_preferences::SyncablePrefMetadata>
      syncable_prefs;
  std::ranges::copy(kChromeSyncablePrefsAllowlist,
                    std::inserter(syncable_prefs, syncable_prefs.end()));
  std::ranges::move(
      common_syncable_prefs_database_.GetAllSyncablePrefsForTest(),  // IN-TEST
      std::inserter(syncable_prefs, syncable_prefs.end()));
  return syncable_prefs;
}
}  // namespace browser_sync
