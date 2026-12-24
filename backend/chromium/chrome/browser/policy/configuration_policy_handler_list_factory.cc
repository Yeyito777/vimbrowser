// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/policy/configuration_policy_handler_list_factory.h"

#include <limits.h>
#include <stddef.h>

#include <memory>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/browsing_data/browsing_data_lifetime_policy_handler.h"
#include "chrome/browser/first_party_sets/first_party_sets_overrides_policy_handler.h"
#include "chrome/browser/net/disk_cache_dir_policy_handler.h"
#include "chrome/browser/net/explicitly_allowed_network_ports_policy_handler.h"
#include "chrome/browser/net/secure_dns_policy_handler.h"
#include "chrome/browser/performance_manager/public/user_tuning/memory_saver_policy_handler.h"
#include "chrome/browser/policy/browsing_history_policy_handler.h"
#include "chrome/browser/policy/developer_tools_availability_list_policy_handler.h"
#include "chrome/browser/policy/developer_tools_policy_handler.h"
#include "chrome/browser/policy/file_selection_dialogs_policy_handler.h"
#include "chrome/browser/policy/homepage_location_policy_handler.h"
#include "chrome/browser/policy/javascript_policy_handler.h"
#include "chrome/browser/prefetch/pref_names.h"
#include "chrome/browser/profiles/chrome_incognito_mode_policy_handler.h"
#include "chrome/browser/profiles/force_safe_search_policy_handler.h"
#include "chrome/browser/profiles/force_youtube_safety_mode_policy_handler.h"
#include "chrome/browser/sessions/restore_on_startup_policy_handler.h"
#include "chrome/browser/ssl/secure_origin_policy_handler.h"
#include "chrome/common/channel_info.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/common/pref_names.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/bookmarks/managed/managed_bookmarks_policy_handler.h"
#include "components/browsing_data/core/pref_names.h"
#include "components/certificate_transparency/pref_names.h"
#include "components/component_updater/pref_names.h"
#include "components/content_settings/core/browser/cookie_settings_policy_handler.h"
#include "components/content_settings/core/common/pref_names.h"
#include "components/custom_handlers/pref_names.h"
#include "components/embedder_support/pref_names.h"
#include "components/enterprise/content/copy_prevention_settings_policy_handler.h"
#include "components/enterprise/content/pref_names.h"
#include "components/history/core/common/pref_names.h"
#include "components/language/core/browser/pref_names.h"
#include "components/metrics/metrics_pref_names.h"
#include "components/network_time/network_time_pref_names.h"
#include "components/ntp_tiles/enterprise/ntp_shortcuts_policy_handler.h"
#include "components/omnibox/browser/omnibox_prefs.h"
#include "components/performance_manager/public/user_tuning/prefs.h"
#include "components/policy/core/browser/boolean_disabling_policy_handler.h"
#include "components/policy/core/browser/configuration_policy_handler.h"
#include "components/policy/core/browser/configuration_policy_handler_list.h"
#include "components/policy/core/browser/configuration_policy_handler_parameters.h"
#include "components/policy/core/browser/url_list/url_allowlist_policy_handler.h"
#include "components/policy/core/browser/url_list/url_blocklist_policy_handler.h"
#include "components/policy/core/browser/url_list/url_scheme_list_policy_handler.h"
#include "components/policy/core/common/policy_details.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "components/policy/core/common/schema.h"
#include "components/policy/policy_constants.h"
#include "components/proxy_config/proxy_override_rules_policy_handler.h"
#include "components/proxy_config/proxy_policy_handler.h"
#include "components/safe_browsing/buildflags.h"
#include "components/safe_browsing/core/common/safe_browsing_policy_handler.h"
#include "components/safe_browsing/core/common/safe_browsing_prefs.h"
#include "components/search_engines/enterprise/default_search_policy_handler.h"
#include "components/search_engines/search_engines_pref_names.h"
#include "components/security_interstitials/core/https_only_mode_policy_handler.h"
#include "components/security_interstitials/core/pref_names.h"
#include "components/signin/public/base/signin_pref_names.h"
#include "components/spellcheck/spellcheck_buildflags.h"
#include "components/sync/base/pref_names.h"
#include "components/sync/service/sync_policy_handler.h"
#include "components/themes/theme_color_policy_handler.h"
#include "components/unified_consent/pref_names.h"
#include "components/version_info/channel.h"
#include "content/public/common/content_switches.h"
#include "pdf/buildflags.h"

#include "chrome/browser/download/default_download_dir_policy_handler.h"
#include "chrome/browser/download/download_auto_open_policy_handler.h"
#include "chrome/browser/download/download_dir_policy_handler.h"
#include "chrome/browser/policy/battery_saver_policy_handler.h"
#include "components/headless/policy/headless_mode_policy_handler.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/enterprise/platform_auth/extensible_enterprise_sso_policy_handler.h"
#endif  // BUILDFLAG(IS_MAC)

#include "chrome/browser/policy/browser_signin_policy_handler.h"
#include "components/enterprise/idle/idle_timeout_policy_handler.h"

#if BUILDFLAG(ENABLE_PDF)
#include "chrome/browser/pdf/pdf_pref_names.h"
#endif  // BUILDFLAG(ENABLE_PDF)

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
#include "components/proxy_config/proxy_config_pref_names.h"
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)

namespace policy {
namespace {

// List of policy types to preference names. This is used for simple policies
// that directly map to a single preference.
// clang-format off
const PolicyToPreferenceMapEntry kSimplePolicyMap[] = {
// Policies for all platforms - Start
  { key::kAutoplayAllowed,
    prefs::kAutoplayAllowed,
    base::Value::Type::BOOLEAN },
  { key::kAutoplayAllowlist,
    prefs::kAutoplayAllowlist,
    base::Value::Type::LIST },
  { key::kClipboardAllowedForUrls,
    prefs::kManagedClipboardAllowedForUrls,
    base::Value::Type::LIST },
  { key::kClipboardBlockedForUrls,
    prefs::kManagedClipboardBlockedForUrls,
    base::Value::Type::LIST },
  { key::kComponentUpdatesEnabled,
    prefs::kComponentUpdatesEnabled,
    base::Value::Type::BOOLEAN },
  { key::kDataURLWhitespacePreservationEnabled,
    prefs::kDataURLWhitespacePreservationEnabled,
    base::Value::Type::BOOLEAN },
  { key::kDefaultClipboardSetting,
    prefs::kManagedDefaultClipboardSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultNotificationsSetting,
    prefs::kManagedDefaultNotificationsSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultPopupsSetting,
    prefs::kManagedDefaultPopupsSetting,
    base::Value::Type::INTEGER },
  { key::kDisableSafeBrowsingProceedAnyway,
    prefs::kSafeBrowsingProceedAnywayDisabled,
    base::Value::Type::BOOLEAN },
  { key::kEditBookmarksEnabled,
    bookmarks::prefs::kEditBookmarksEnabled,
    base::Value::Type::BOOLEAN },
  { key::kBookmarkBarEnabled,
    bookmarks::prefs::kShowBookmarkBar,
    base::Value::Type::BOOLEAN },
  { key::kNotificationsAllowedForUrls,
    prefs::kManagedNotificationsAllowedForUrls,
    base::Value::Type::LIST },
  { key::kNotificationsBlockedForUrls,
    prefs::kManagedNotificationsBlockedForUrls,
    base::Value::Type::LIST },
  { key::kPopupsAllowedForUrls,
    prefs::kManagedPopupsAllowedForUrls,
    base::Value::Type::LIST },
  { key::kPopupsBlockedForUrls,
    prefs::kManagedPopupsBlockedForUrls,
    base::Value::Type::LIST },
  { key::kNetworkPredictionOptions, prefetch::prefs::kNetworkPredictionOptions,
    base::Value::Type::INTEGER },
  { key::kSafeBrowsingAllowlistDomains,
    prefs::kSafeBrowsingAllowlistDomains,
    base::Value::Type::LIST },
  { key::kSafeBrowsingEnabled,
    prefs::kSafeBrowsingEnabled,
    base::Value::Type::BOOLEAN },
  { key::kSafeBrowsingProxiedRealTimeChecksAllowed,
    prefs::kHashPrefixRealTimeChecksAllowedByPolicy,
    base::Value::Type::BOOLEAN },
  { key::kSavingBrowserHistoryDisabled,
    prefs::kSavingBrowserHistoryDisabled,
    base::Value::Type::BOOLEAN },
  { key::kSameOriginTabCaptureAllowedByOrigins,
    prefs::kSameOriginTabCaptureAllowedByOrigins,
    base::Value::Type::LIST },
  { key::kScreenCaptureAllowed,
    prefs::kScreenCaptureAllowed,
    base::Value::Type::BOOLEAN },
  { key::kScreenCaptureAllowedByOrigins,
    prefs::kScreenCaptureAllowedByOrigins,
    base::Value::Type::LIST },
  { key::kTabCaptureAllowedByOrigins,
    prefs::kTabCaptureAllowedByOrigins,
    base::Value::Type::LIST },
  { key::kWindowCaptureAllowedByOrigins,
    prefs::kWindowCaptureAllowedByOrigins,
    base::Value::Type::LIST },
  { key::kHttpAllowlist,
    prefs::kHttpAllowlist,
    base::Value::Type::LIST },
  { key::kHttpsUpgradesEnabled,
    prefs::kHttpsUpgradesEnabled,
    base::Value::Type::BOOLEAN },
  { key::kDataUrlInSvgUseEnabled,
    prefs::kDataUrlInSvgUseEnabled,
    base::Value::Type::BOOLEAN },
  { key::kPartitionedBlobUrlUsage,
    prefs::kPartitionedBlobUrlUsage,
    base::Value::Type::BOOLEAN },
  { key::kLegacyCookieScopeEnabled,
    prefs::kManagedDefaultLegacyCookieScope,
    base::Value::Type::INTEGER },
  { key::kLegacyCookieScopeEnabledForDomainList,
    prefs::kManagedLegacyCookieScopeForDomains,
    base::Value::Type::LIST },
  { key::kGloballyScopeHTTPAuthCacheEnabled,
    prefs::kGloballyScopeHTTPAuthCacheEnabled,
    base::Value::Type::BOOLEAN},
  { key::kDownloadRestrictions,
    policy::policy_prefs::kDownloadRestrictions,
    base::Value::Type::INTEGER },
  { key::kServiceWorkerToControlSrcdocIframeEnabled,
    prefs::kServiceWorkerToControlSrcdocIframeEnabled,
    base::Value::Type::BOOLEAN},
  { key::kSharedWorkerBlobURLFixEnabled,
    prefs::kSharedWorkerBlobURLFixEnabled,
    base::Value::Type::BOOLEAN},
  { key::kAllowDeletingBrowserHistory,
    prefs::kAllowDeletingBrowserHistory,
    base::Value::Type::BOOLEAN },
  { key::kClearWindowNameForNewBrowsingContextGroup,
    prefs::kClearWindowNameForNewBrowsingContextGroup,
    base::Value::Type::BOOLEAN },
  { key::kPrefetchWithServiceWorkerEnabled,
    prefs::kPrefetchWithServiceWorkerEnabled,
    base::Value::Type::BOOLEAN },
  { key::kStaticStorageQuotaEnabled,
    prefs::kStaticStorageQuotaEnabled,
    base::Value::Type::BOOLEAN },
  { key::kNewTabPageLocation,
    prefs::kNewTabPageLocationOverride,
    base::Value::Type::STRING },
  { key::kLocalNetworkAccessPermissionsPolicyDefaultEnabled,
    policy_prefs::kLocalNetworkAccessPermissionsPolicyDefaultEnabled,
    base::Value::Type::BOOLEAN },
// Policies for all platforms - End
  { key::kAdsSettingForIntrusiveAdsSites,
    prefs::kManagedDefaultAdsSetting,
    base::Value::Type::INTEGER },
  { key::kAllowCrossOriginAuthPrompt,
    prefs::kAllowCrossOriginAuthPrompt,
    base::Value::Type::BOOLEAN },
  { key::kAllowDinosaurEasterEgg,
    prefs::kAllowDinosaurEasterEgg,
    base::Value::Type::BOOLEAN },
  { key::kAmbientAuthenticationInPrivateModesEnabled,
    prefs::kAmbientAuthenticationInPrivateModesEnabled,
    base::Value::Type::INTEGER },
  { key::kAudioCaptureAllowed,
    prefs::kAudioCaptureAllowed,
    base::Value::Type::BOOLEAN },
  { key::kAudioCaptureAllowedUrls,
    prefs::kAudioCaptureAllowedUrls,
    base::Value::Type::LIST },
  { key::kAutoOpenAllowedForURLs,
    prefs::kDownloadAllowedURLsForOpenByPolicy,
    base::Value::Type::LIST },
  { key::kScreenCaptureWithoutGestureAllowedForOrigins,
    prefs::kScreenCaptureWithoutGestureAllowedForOrigins,
    base::Value::Type::LIST },
  { key::kFileOrDirectoryPickerWithoutGestureAllowedForOrigins,
    prefs::kFileOrDirectoryPickerWithoutGestureAllowedForOrigins,
    base::Value::Type::LIST },
  { key::kBasicAuthOverHttpEnabled,
    prefs::kBasicAuthOverHttpEnabled,
    base::Value::Type::BOOLEAN },
  { key::kCompressionDictionaryTransportEnabled,
    prefs::kCompressionDictionaryTransportEnabled,
    base::Value::Type::BOOLEAN },
  { key::kDNSInterceptionChecksEnabled,
    prefs::kDNSInterceptionChecksEnabled,
    base::Value::Type::BOOLEAN },
  { key::kDefaultFileSystemReadGuardSetting,
    prefs::kManagedDefaultFileSystemReadGuardSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultFileSystemWriteGuardSetting,
    prefs::kManagedDefaultFileSystemWriteGuardSetting,
    base::Value::Type::INTEGER },
  { key::kOriginKeyedProcessesEnabled,
    prefs::kOriginKeyedProcessesEnabled,
    base::Value::Type::BOOLEAN },
  { key::kDefaultIdleDetectionSetting,
    prefs::kManagedDefaultIdleDetectionSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultImagesSetting,
    prefs::kManagedDefaultImagesSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultInsecureContentSetting,
    prefs::kManagedDefaultInsecureContentSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultLocalFontsSetting,
    prefs::kManagedDefaultLocalFontsSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultMediaStreamSetting,
    prefs::kManagedDefaultMediaStreamSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultSearchProviderContextMenuAccessAllowed,
    prefs::kDefaultSearchProviderContextMenuAccessAllowed,
    base::Value::Type::BOOLEAN },
  { key::kDefaultWebHidGuardSetting,
    prefs::kManagedDefaultWebHidGuardSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultDirectSocketsPrivateNetworkAccessSetting,
    prefs::kManagedDefaultDirectSocketsPrivateNetworkAccessSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultDirectSocketsSetting,
    prefs::kManagedDefaultDirectSocketsSetting,
    base::Value::Type::INTEGER },
  { key::kDirectSocketsAllowedForUrls,
    prefs::kManagedDirectSocketsAllowedForUrls,
    base::Value::Type::LIST },
  { key::kDirectSocketsBlockedForUrls,
    prefs::kManagedDirectSocketsBlockedForUrls,
    base::Value::Type::LIST },
  { key::kDirectSocketsPrivateNetworkAccessAllowedForUrls,
    prefs::kManagedDirectSocketsPrivateNetworkAccessAllowedForUrls,
    base::Value::Type::LIST },
  { key::kDirectSocketsPrivateNetworkAccessBlockedForUrls,
    prefs::kManagedDirectSocketsPrivateNetworkAccessBlockedForUrls,
    base::Value::Type::LIST },
  { key::kDefaultControlledFrameSetting,
    prefs::kManagedDefaultControlledFrameSetting,
    base::Value::Type::INTEGER },
  { key::kControlledFrameAllowedForUrls,
    prefs::kManagedControlledFrameAllowedForUrls,
    base::Value::Type::LIST },
  { key::kControlledFrameBlockedForUrls,
    prefs::kManagedControlledFrameBlockedForUrls,
    base::Value::Type::LIST },
  { key::kDisable3DAPIs,
    prefs::kDisable3DAPIs,
    base::Value::Type::BOOLEAN },
  { key::kEnableUnsafeSwiftShader,
    prefs::kEnableUnsafeSwiftShader,
    base::Value::Type::BOOLEAN },
  { key::kEnableAuthNegotiatePort,
    prefs::kEnableAuthNegotiatePort,
    base::Value::Type::BOOLEAN },
  { key::kEnableOnlineRevocationChecks,
    prefs::kCertRevocationCheckingEnabled,
    base::Value::Type::BOOLEAN },
  { key::kFetchKeepaliveDurationSecondsOnShutdown,
    prefs::kFetchKeepaliveDurationOnShutdown,
    base::Value::Type::INTEGER },
  { key::kFileSystemReadAskForUrls,
    prefs::kManagedFileSystemReadAskForUrls,
    base::Value::Type::LIST },
  { key::kFileSystemReadBlockedForUrls,
    prefs::kManagedFileSystemReadBlockedForUrls,
    base::Value::Type::LIST },
  { key::kFileSystemWriteAskForUrls,
    prefs::kManagedFileSystemWriteAskForUrls,
    base::Value::Type::LIST },
  { key::kFileSystemWriteBlockedForUrls,
    prefs::kManagedFileSystemWriteBlockedForUrls,
    base::Value::Type::LIST },
  { key::kForcedLanguages,
    language::prefs::kForcedLanguages,
    base::Value::Type::LIST },
  { key::kHomepageIsNewTabPage,
    prefs::kHomePageIsNewTabPage,
    base::Value::Type::BOOLEAN },
  { key::kImagesAllowedForUrls,
    prefs::kManagedImagesAllowedForUrls,
    base::Value::Type::LIST },
  { key::kImagesBlockedForUrls,
    prefs::kManagedImagesBlockedForUrls,
    base::Value::Type::LIST },
  { key::kShowHomeButton,
    prefs::kShowHomeButton,
    base::Value::Type::BOOLEAN },
  { key::kInsecureContentAllowedForUrls,
    prefs::kManagedInsecureContentAllowedForUrls,
    base::Value::Type::LIST },
  { key::kInsecureContentBlockedForUrls,
    prefs::kManagedInsecureContentBlockedForUrls,
    base::Value::Type::LIST },
  { key::kIntranetRedirectBehavior,
    omnibox::kIntranetRedirectBehavior,
    base::Value::Type::INTEGER },
  { key::kIsolateOrigins,
    prefs::kIsolateOrigins,
    base::Value::Type::STRING },
  { key::kLocalFontsAllowedForUrls,
    prefs::kManagedLocalFontsAllowedForUrls,
    base::Value::Type::LIST },
  { key::kLocalFontsBlockedForUrls,
    prefs::kManagedLocalFontsBlockedForUrls,
    base::Value::Type::LIST },
  { key::kMaxConnectionsPerProxy,
    prefs::kMaxConnectionsPerProxy,
    base::Value::Type::INTEGER },
  { key::kOriginAgentClusterDefaultEnabled,
    prefs::kOriginAgentClusterDefaultEnabled,
    base::Value::Type::BOOLEAN},
  { key::kPasswordProtectionChangePasswordURL,
    prefs::kPasswordProtectionChangePasswordURL,
    base::Value::Type::STRING },
  { key::kPasswordProtectionLoginURLs,
    prefs::kPasswordProtectionLoginURLs,
    base::Value::Type::LIST },
  { key::kPasswordProtectionWarningTrigger,
    prefs::kPasswordProtectionWarningTrigger,
    base::Value::Type::INTEGER },
#if BUILDFLAG(ENABLE_PDF)
  { key::kPdfLocalFileAccessAllowedForDomains,
    prefs::kPdfLocalFileAccessAllowedForDomains,
    base::Value::Type::LIST},
#endif  // BUILDFLAG(ENABLE_PDF)
  { key::kPromptOnMultipleMatchingCertificates,
    prefs::kPromptOnMultipleMatchingCertificates,
    base::Value::Type::BOOLEAN },
  { key::kQuicAllowed,
    prefs::kQuicAllowed,
    base::Value::Type::BOOLEAN },
  { key::kRemoteDebuggingAllowed,
    prefs::kDevToolsRemoteDebuggingAllowed,
    base::Value::Type::BOOLEAN },
  { key::kRestoreOnStartupURLs,
    prefs::kURLsToRestoreOnStartup,
    base::Value::Type::LIST },
  { key::kSharedArrayBufferUnrestrictedAccessAllowed,
    prefs::kSharedArrayBufferUnrestrictedAccessAllowed,
    base::Value::Type::BOOLEAN },
  { key::kSignedHTTPExchangeEnabled,
    prefs::kSignedHTTPExchangeEnabled,
    base::Value::Type::BOOLEAN },
  { key::kSitePerProcess,
    prefs::kSitePerProcess,
    base::Value::Type::BOOLEAN },
#if BUILDFLAG(ENABLE_SPELLCHECK)
  { key::kSpellCheckServiceEnabled,
    spellcheck::prefs::kSpellCheckUseSpellingService,
    base::Value::Type::BOOLEAN },
  { key::kSpellcheckEnabled,
    spellcheck::prefs::kSpellCheckEnable,
    base::Value::Type::BOOLEAN },
#endif  // BUILDFLAG(ENABLE_SPELLCHECK)
  { key::kVideoCaptureAllowed,
    prefs::kVideoCaptureAllowed,
    base::Value::Type::BOOLEAN },
  { key::kVideoCaptureAllowedUrls,
    prefs::kVideoCaptureAllowedUrls,
    base::Value::Type::LIST },
  { key::kWPADQuickCheckEnabled,
    prefs::kQuickCheckEnabled,
    base::Value::Type::BOOLEAN },
  { key::kWebHidAskForUrls,
    prefs::kManagedWebHidAskForUrls,
    base::Value::Type::LIST },
  { key::kWebHidBlockedForUrls,
    prefs::kManagedWebHidBlockedForUrls,
    base::Value::Type::LIST },
  { key::kWebRtcIPHandling,
    prefs::kWebRTCIPHandlingPolicy,
    base::Value::Type::STRING },
  { key::kWebRtcIPHandlingUrl,
    prefs::kWebRTCIPHandlingUrl,
    base::Value::Type::LIST },
  { key::kWebRtcLocalIpsAllowedUrls,
    prefs::kWebRtcLocalIpsAllowedUrls,
    base::Value::Type::LIST },
  { key::kWebRtcPostQuantumKeyAgreement,
    prefs::kWebRTCPostQuantumKeyAgreement,
    base::Value::Type::BOOLEAN },
  { key::kWebRtcDiagnosticLogCollectionAllowedForOrigins,
    prefs::kWebRTCDiagnosticLogCollectionAllowedForOrigins,
    base::Value::Type::LIST },
  { key::kAlternateErrorPagesEnabled,
    embedder_support::kAlternateErrorPagesEnabled,
    base::Value::Type::BOOLEAN },
  { key::kBuiltInDnsClientEnabled,
    prefs::kBuiltInDnsClientEnabled,
    base::Value::Type::BOOLEAN },
  { key::kAdditionalDnsQueryTypesEnabled,
    prefs::kAdditionalDnsQueryTypesEnabled,
    base::Value::Type::BOOLEAN },
  { key::kSafeBrowsingExtendedReportingEnabled,
    prefs::kSafeBrowsingScoutReportingEnabled,
    base::Value::Type::BOOLEAN },
  { key::kForceGoogleSafeSearch,
    policy_prefs::kForceGoogleSafeSearch,
    base::Value::Type::BOOLEAN },
  { key::kForceYouTubeRestrict,
    policy::policy_prefs::kForceYouTubeRestrict,
    base::Value::Type::INTEGER },
  { key::kDefaultCookiesSetting,
    prefs::kManagedDefaultCookiesSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultJavaScriptJitSetting,
    prefs::kManagedDefaultJavaScriptJitSetting,
    base::Value::Type::INTEGER },
  { key::kDefaultJavaScriptOptimizerSetting,
    prefs::kManagedDefaultJavaScriptOptimizerSetting,
    base::Value::Type::INTEGER },
  { key::kCookiesAllowedForUrls,
    prefs::kManagedCookiesAllowedForUrls,
    base::Value::Type::LIST },
  { key::kCookiesBlockedForUrls,
    prefs::kManagedCookiesBlockedForUrls,
    base::Value::Type::LIST },
  { key::kCookiesSessionOnlyForUrls,
    prefs::kManagedCookiesSessionOnlyForUrls,
    base::Value::Type::LIST },
  { key::kJavaScriptAllowedForUrls,
    prefs::kManagedJavaScriptAllowedForUrls,
    base::Value::Type::LIST },
  { key::kJavaScriptBlockedForUrls,
    prefs::kManagedJavaScriptBlockedForUrls,
    base::Value::Type::LIST },
  { key::kJavaScriptJitAllowedForSites,
    prefs::kManagedJavaScriptJitAllowedForSites,
    base::Value::Type::LIST },
  { key::kJavaScriptJitBlockedForSites,
    prefs::kManagedJavaScriptJitBlockedForSites,
    base::Value::Type::LIST },
  { key::kJavaScriptOptimizerAllowedForSites,
    prefs::kManagedJavaScriptOptimizerAllowedForSites,
    base::Value::Type::LIST },
  { key::kJavaScriptOptimizerBlockedForSites,
    prefs::kManagedJavaScriptOptimizerBlockedForSites,
    base::Value::Type::LIST },
  { key::kDefaultGeolocationSetting,
    prefs::kManagedDefaultGeolocationSetting,
    base::Value::Type::INTEGER },
  { key::kPreciseGeolocationAllowedForUrls,
    prefs::kManagedPreciseGeolocationAllowedForUrls,
    base::Value::Type::LIST },
  { key::kGeolocationBlockedForUrls,
    prefs::kManagedGeolocationBlockedForUrls,
    base::Value::Type::LIST },
#if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_WIN) \
     || BUILDFLAG(IS_MAC)
  { key::kRequireOnlineRevocationChecksForLocalAnchors,
    prefs::kCertRevocationCheckingRequiredLocalAnchors,
    base::Value::Type::BOOLEAN },
  { key::kSafeBrowsingSurveysEnabled,
    prefs::kSafeBrowsingSurveysEnabled,
    base::Value::Type::BOOLEAN },
#endif  // #if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_LINUX)
        // || BUILDFLAG(IS_WIN)  || BUILDFLAG(IS_MAC)
#if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_WIN)
  { key::kFullscreenAllowed,
    prefs::kFullscreenAllowed,
    base::Value::Type::BOOLEAN },
#endif  // #if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_LINUX)
        // || BUILDFLAG(IS_WIN)
  { key::kAutomaticFullscreenAllowedForUrls,
    prefs::kManagedAutomaticFullscreenAllowedForUrls,
    base::Value::Type::LIST },
  { key::kAutomaticFullscreenBlockedForUrls,
    prefs::kManagedAutomaticFullscreenBlockedForUrls,
    base::Value::Type::LIST },
  { key::kAuthSchemes,
    prefs::kAuthSchemes,
    base::Value::Type::STRING },
  { key::kDisableAuthNegotiateCnameLookup,
    prefs::kDisableAuthNegotiateCnameLookup,
    base::Value::Type::BOOLEAN },
  { key::kAuthNegotiateDelegateAllowlist,
    prefs::kAuthNegotiateDelegateAllowlist,
    base::Value::Type::STRING },
  { key::kAuthServerAllowlist,
    prefs::kAuthServerAllowlist,
    base::Value::Type::STRING },
  { key::kPromptForDownloadLocation,
    prefs::kPromptForDownload,
    base::Value::Type::BOOLEAN },
  { key::kDefaultSensorsSetting,
    prefs::kManagedDefaultSensorsSetting,
    base::Value::Type::INTEGER },
  { key::kSensorsAllowedForUrls,
    prefs::kManagedSensorsAllowedForUrls,
    base::Value::Type::LIST },
  { key::kSensorsBlockedForUrls,
    prefs::kManagedSensorsBlockedForUrls,
    base::Value::Type::LIST },

  { key::kDefaultWebBluetoothGuardSetting,
    prefs::kManagedDefaultWebBluetoothGuardSetting,
    base::Value::Type::INTEGER },
  { key::kEncryptedClientHelloEnabled,
    prefs::kEncryptedClientHelloEnabled,
    base::Value::Type::BOOLEAN },
  { key::kPreferSlowCiphers,
    prefs::kPreferSlowCiphers,
    base::Value::Type::STRING },
  { key::kPreferSlowKexAlgorithms,
    prefs::kPreferSlowKexAlgorithms,
    base::Value::Type::STRING },
  { key::kTLS13EarlyDataEnabled,
    prefs::kTLS13EarlyDataEnabled,
    base::Value::Type::BOOLEAN },
  { key::kSSLErrorOverrideAllowed,
    prefs::kSSLErrorOverrideAllowed,
    base::Value::Type::BOOLEAN },
  { key::kSSLErrorOverrideAllowedForOrigins,
    prefs::kSSLErrorOverrideAllowedForOrigins,
    base::Value::Type::LIST },
  { key::kAllowedDomainsForApps,
    prefs::kAllowedDomainsForApps,
    base::Value::Type::STRING },
  { key::kWebRtcUdpPortRange,
    prefs::kWebRTCUDPPortRange,
    base::Value::Type::STRING },
  { key::kDefaultSerialGuardSetting,
    prefs::kManagedDefaultSerialGuardSetting,
    base::Value::Type::INTEGER },
  { key::kSerialAskForUrls,
    prefs::kManagedSerialAskForUrls,
    base::Value::Type::LIST },
  { key::kSerialBlockedForUrls,
    prefs::kManagedSerialBlockedForUrls,
    base::Value::Type::LIST },
  { key::kDefaultWebUsbGuardSetting,
    prefs::kManagedDefaultWebUsbGuardSetting,
    base::Value::Type::INTEGER },
  { key::kWebUsbAskForUrls,
    prefs::kManagedWebUsbAskForUrls,
    base::Value::Type::LIST },
  { key::kWebUsbBlockedForUrls,
    prefs::kManagedWebUsbBlockedForUrls,
    base::Value::Type::LIST },
  { key::kCoalesceH2ConnectionsWithClientCertificatesForHosts,
    prefs::kH2ClientCertCoalescingHosts,
    base::Value::Type::LIST },
  { key::kSafeSitesFilterBehavior,
    policy_prefs::kSafeSitesFilterBehavior,
    base::Value::Type::INTEGER },
  { key::kIdleDetectionAllowedForUrls,
    prefs::kManagedIdleDetectionAllowedForUrls,
    base::Value::Type::LIST },
  { key::kIdleDetectionBlockedForUrls,
    prefs::kManagedIdleDetectionBlockedForUrls,
    base::Value::Type::LIST },

  { key::kMetricsReportingEnabled,
    metrics::prefs::kMetricsReportingEnabled,
    base::Value::Type::BOOLEAN },

#if BUILDFLAG(IS_LINUX)
  { key::kGSSAPILibraryName,
    prefs::kGSSAPILibraryName,
    base::Value::Type::STRING },
#endif // BUILDFLAG(IS_LINUX)

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_ANDROID)
  { key::kProtectedContentIdentifiersAllowed,
    policy_prefs::kProtectedContentIdentifiersAllowed,
    base::Value::Type::BOOLEAN },
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_ANDROID)

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_LINUX)
  { key::kNetworkServiceSandboxEnabled,
    prefs::kNetworkServiceSandboxEnabled,
    base::Value::Type::BOOLEAN },
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_LINUX)

  { key::kNtlmV2Enabled,
    prefs::kNtlmV2Enabled,
    base::Value::Type::BOOLEAN },

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
  { key::kTotalMemoryLimitMb,
    prefs::kTotalMemoryLimitMb,
    base::Value::Type::INTEGER },
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
  { key::kDefaultBrowserSettingEnabled,
    prefs::kDefaultBrowserSettingEnabled,
    base::Value::Type::BOOLEAN },
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) \
    || BUILDFLAG(IS_CHROMEOS)
  { key::kLiveCaptionEnabled,
    prefs::kLiveCaptionEnabled,
    base::Value::Type::BOOLEAN },
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
        // || BUILDFLAG(IS_CHROMEOS)
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_CHROMEOS)
  // First run import.
  { key::kImportBookmarks,
    prefs::kImportBookmarks,
    base::Value::Type::BOOLEAN },
  { key::kImportHistory,
    prefs::kImportHistory,
    base::Value::Type::BOOLEAN },
  { key::kImportHomepage,
    prefs::kImportHomepage,
    base::Value::Type::BOOLEAN },
  { key::kImportSearchEngine,
    prefs::kImportSearchEngine,
    base::Value::Type::BOOLEAN },

  // Import data dialog: controlled by same policies as first run import, but
  // uses different prefs.

  { key::kHardwareAccelerationModeEnabled,
    prefs::kHardwareAccelerationModeEnabled,
    base::Value::Type::BOOLEAN },
  { key::kForceEphemeralProfiles,
    prefs::kForceEphemeralProfiles,
    base::Value::Type::BOOLEAN },
  { key::kBrowserNetworkTimeQueriesEnabled,
    network_time::prefs::kNetworkTimeQueriesEnabled,
    base::Value::Type::BOOLEAN },
  { key::kAllowFileSelectionDialogs,
    prefs::kAllowFileSelectionDialogs,
    base::Value::Type::BOOLEAN },
  { key::kShowAppsShortcutInBookmarkBar,
    bookmarks::prefs::kShowAppsShortcutInBookmarkBar,
    base::Value::Type::BOOLEAN },
  { key::kDiskCacheSize,
    prefs::kDiskCacheSize,
    base::Value::Type::INTEGER },
  { key::kDisablePrintPreview,
    prefs::kPrintPreviewDisabled,
    base::Value::Type::BOOLEAN },
  { key::kAlwaysOpenPdfExternally,
    prefs::kPluginsAlwaysOpenPdfExternally,
    base::Value::Type::BOOLEAN },
  { key::kPrintPreviewUseSystemDefaultPrinter,
    prefs::kPrintPreviewUseSystemDefaultPrinter,
    base::Value::Type::BOOLEAN },
  { key::kBrowserGuestModeEnforced,
    prefs::kBrowserGuestModeEnforced,
    base::Value::Type::BOOLEAN },
#endif // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_CHROMEOS)

#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_CHROMEOS)
  { key::kAuthNegotiateDelegateByKdcPolicy,
    prefs::kAuthNegotiateDelegateByKdcPolicy,
    base::Value::Type::BOOLEAN },
#endif // BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_CHROMEOS)

  { key::kScrollToTextFragmentEnabled,
    prefs::kScrollToTextFragmentEnabled,
    base::Value::Type::BOOLEAN },
  { key::kIntensiveWakeUpThrottlingEnabled,
    policy::policy_prefs::kIntensiveWakeUpThrottlingEnabled,
    base::Value::Type::BOOLEAN },
  { key::kInsecureFormsWarningsEnabled,
    prefs::kMixedFormsWarningsEnabled,
    base::Value::Type::BOOLEAN },
  { key::kLookalikeWarningAllowlistDomains,
    prefs::kLookalikeWarningAllowlistDomains,
    base::Value::Type::LIST },
  { key::kSuppressDifferentOriginSubframeDialogs,
    prefs::kSuppressDifferentOriginSubframeJSDialogs,
    base::Value::Type::BOOLEAN },

  { key::kCORSNonWildcardRequestHeadersSupport,
    prefs::kCorsNonWildcardRequestHeadersSupport,
    base::Value::Type::BOOLEAN },
#if BUILDFLAG(IS_MAC)
  { key::kWarnBeforeQuittingEnabled,
    prefs::kConfirmToQuitEnabled,
    base::Value::Type::BOOLEAN },
#endif
  { key::kAccessControlAllowMethodsInCORSPreflightSpecConformant,
    prefs::kAccessControlAllowMethodsInCORSPreflightSpecConformant,
    base::Value::Type::BOOLEAN},
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS)
  { key::kForceForegroundPriorityForAllTabs,
    performance_manager::user_tuning::prefs::kForceForegroundPriorityForAllTabs,
    base::Value::Type::BOOLEAN },
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS)
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_LINUX)
  { key::kOutOfProcessSystemDnsResolutionEnabled,
    prefs::kOutOfProcessSystemDnsResolutionEnabled,
    base::Value::Type::BOOLEAN },
#endif  // BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_LINUX)
  { key::kSafeBrowsingDeepScanningEnabled,
    prefs::kSafeBrowsingDeepScanningEnabled,
    base::Value::Type::BOOLEAN },
  { key::kAllowBackForwardCacheForCacheControlNoStorePageEnabled,
    policy_prefs::kAllowBackForwardCacheForCacheControlNoStorePageEnabled,
    base::Value::Type::BOOLEAN},
  { key::kXSLTEnabled,
    policy_prefs::kXSLTEnabled,
    base::Value::Type::BOOLEAN},
  { key::kStandardizedBrowserZoomEnabled,
    policy_prefs::kStandardizedBrowserZoomEnabled,
    base::Value::Type::BOOLEAN},
  { key::kIPv6ReachabilityOverrideEnabled,
    prefs::kIPv6ReachabilityOverrideEnabled,
    base::Value::Type::BOOLEAN },
  { key::kDevToolsGoogleDeveloperProgramProfileAvailability,
    prefs::kDevToolsGoogleDeveloperProgramProfileAvailability,
    base::Value::Type::INTEGER },
#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN) || BUILDFLAG(IS_ANDROID)
  { key::kChromeForTestingAllowed,
    prefs::kChromeForTestingAllowed,
    base::Value::Type::BOOLEAN },
#endif

  { key::kCACertificates,
    prefs::kCACertificates,
    base::Value::Type::LIST },
  { key::kCACertificatesWithConstraints,
    prefs::kCACertificatesWithConstraints,
    base::Value::Type::LIST },
  { key::kCADistrustedCertificates,
    prefs::kCADistrustedCertificates,
    base::Value::Type::LIST },
  { key::kCAHintCertificates,
    prefs::kCAHintCertificates,
    base::Value::Type::LIST },
  { key::kLocalNetworkAccessRestrictionsTemporaryOptOut,
    prefs::kManagedLocalNetworkAccessRestrictionsTemporaryOptOut,
    base::Value::Type::BOOLEAN },
  { key::kLocalNetworkAccessIpAddressSpaceOverrides,
    prefs::kManagedLocalNetworkAccessIpAddressSpaceOverrides,
    base::Value::Type::LIST },
  { key::kLocalNetworkAccessAllowedForUrls,
    prefs::kManagedLocalNetworkAccessAllowedForUrls,
    base::Value::Type::LIST },
  { key::kLocalNetworkAccessBlockedForUrls,
    prefs::kManagedLocalNetworkAccessBlockedForUrls,
    base::Value::Type::LIST },
  { key::kLocalNetworkAllowedForUrls,
    prefs::kManagedLocalNetworkAllowedForUrls,
    base::Value::Type::LIST },
  { key::kLocalNetworkBlockedForUrls,
    prefs::kManagedLocalNetworkBlockedForUrls,
    base::Value::Type::LIST },
  { key::kLoopbackNetworkAllowedForUrls,
    prefs::kManagedLoopbackNetworkAllowedForUrls,
    base::Value::Type::LIST },
  { key::kLoopbackNetworkBlockedForUrls,
    prefs::kManagedLoopbackNetworkBlockedForUrls,
    base::Value::Type::LIST },
  { key::kCAPlatformIntegrationEnabled,
    prefs::kCAPlatformIntegrationEnabled,
    base::Value::Type::BOOLEAN },

  { key::kWebAudioOutputBufferingEnabled,
    prefs::kWebAudioOutputBufferingEnabled,
    base::Value::Type::BOOLEAN },
#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
  { key::kEnableProxyOverrideRulesForAllUsers,
    proxy_config::prefs::kEnableProxyOverrideRulesForAllUsers,
    base::Value::Type::INTEGER },
#endif // BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
};
// clang-format on

// Mapping of policies to preferences with schema validation. Used for simple
// policies that directly map to a single preference.
// TODO(crbug.com/393395937): Move existing usages of
// SimpleSchemaValidatingPolicyHandler to kSchemaValidatingPolicyMap.
// clang-format off
const SchemaValidatingPolicyToPreferenceMapEntry kSchemaValidatingPolicyMap[] =
    {
  // Policies for all platforms - Start.
  // Policies for all platforms - End.
};
// clang-format on

// Future policies are not supported on Stable and Beta by default.
bool AreFuturePoliciesEnabledByDefault() {
  // Enable future policies for branded browser tests.
  if (base::CommandLine::ForCurrentProcess()->HasSwitch(switches::kTestType)) {
    return true;
  }
  version_info::Channel channel = chrome::GetChannel();
  return channel != version_info::Channel::STABLE &&
         channel != version_info::Channel::BETA;
}

}  // namespace

void PopulatePolicyHandlerParameters(PolicyHandlerParameters* parameters) {
}

std::unique_ptr<ConfigurationPolicyHandlerList> BuildHandlerList(
    const Schema& chrome_schema) {
  std::unique_ptr<ConfigurationPolicyHandlerList> handlers(
      new ConfigurationPolicyHandlerList(
          base::BindRepeating(&PopulatePolicyHandlerParameters),
          base::BindRepeating(&GetChromePolicyDetails),
          AreFuturePoliciesEnabledByDefault()));
  for (const PolicyToPreferenceMapEntry& entry : kSimplePolicyMap) {
    handlers->AddHandler(std::make_unique<SimplePolicyHandler>(
        entry.policy_name, entry.preference_path, entry.value_type));
  }

  for (const auto& entry : kSchemaValidatingPolicyMap) {
    handlers->AddHandler(std::make_unique<SimpleSchemaValidatingPolicyHandler>(
        entry.policy_name, entry.preference_path, chrome_schema, entry.strategy,
        entry.recommended_permission, entry.mandatory_permission));
  }

  // Policies for all platforms - Start
  handlers->AddHandler(std::make_unique<ChromeIncognitoModePolicyHandler>());

  handlers->AddHandler(std::make_unique<DefaultSearchPolicyHandler>());
  handlers->AddHandler(
      std::make_unique<bookmarks::ManagedBookmarksPolicyHandler>(
          chrome_schema));
  handlers->AddHandler(
      std::make_unique<safe_browsing::SafeBrowsingPolicyHandler>());
  handlers->AddHandler(std::make_unique<syncer::SyncPolicyHandler>());
  handlers->AddHandler(
      std::make_unique<URLAllowlistPolicyHandler>(key::kURLAllowlist));
  handlers->AddHandler(
      std::make_unique<URLBlocklistPolicyHandler>(key::kURLBlocklist));

  handlers->AddHandler(std::make_unique<SimpleDeprecatingPolicyHandler>(
      std::make_unique<SimplePolicyHandler>(
          key::kUrlKeyedAnonymizedDataCollectionEnabled,
          unified_consent::prefs::kUrlKeyedAnonymizedDataCollectionEnabled,
          base::Value::Type::BOOLEAN),
      std::make_unique<BooleanDisablingPolicyHandler>(
          key::kUrlKeyedMetricsAllowed,
          unified_consent::prefs::kUrlKeyedAnonymizedDataCollectionEnabled)));

  handlers->AddHandler(std::make_unique<DeveloperToolsPolicyHandler>());

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) || \
    BUILDFLAG(IS_CHROMEOS)
  handlers->AddHandler(
      std::make_unique<DeveloperToolsAvailabilityListPolicyHandler>(
          key::kDeveloperToolsAvailabilityAllowlist,
          prefs::kDeveloperToolsAvailabilityAllowlist));

  handlers->AddHandler(
      std::make_unique<DeveloperToolsAvailabilityListPolicyHandler>(
          key::kDeveloperToolsAvailabilityBlocklist,
          prefs::kDeveloperToolsAvailabilityBlocklist));
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) \
        // || BUILDFLAG(IS_CHROMEOS)

  // Policies for all platforms - End

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) || \
    BUILDFLAG(IS_CHROMEOS)
  handlers->AddHandler(std::make_unique<IntRangePolicyHandler>(
      key::kMemorySaverModeSavings,
      performance_manager::user_tuning::prefs::kMemorySaverModeAggressiveness,
      static_cast<int>(performance_manager::user_tuning::prefs::
                           MemorySaverModeAggressiveness::kConservative),
      static_cast<int>(performance_manager::user_tuning::prefs::
                           MemorySaverModeAggressiveness::kAggressive),
      false));
  handlers->AddHandler(
      std::make_unique<performance_manager::MemorySaverPolicyHandler>());
  // Note: This needs to be created after `DefaultSearchPolicyHandler`.

  handlers->AddHandler(
      std::make_unique<SearchAggregatorPolicyHandler>(chrome_schema));

  handlers->AddHandler(
      std::make_unique<NTPShortcutsPolicyHandler>(chrome_schema));
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) ||
        // BUILDFLAG(IS_CHROMEOS)

  handlers->AddHandler(
      std::make_unique<SimpleJsonStringSchemaValidatingPolicyHandler>(
          key::kAutoSelectCertificateForUrls,
          prefs::kManagedAutoSelectCertificateForUrls,
          chrome_schema.GetValidationSchema(),
          SimpleSchemaValidatingPolicyHandler::RECOMMENDED_ALLOWED,
          SimpleSchemaValidatingPolicyHandler::MANDATORY_ALLOWED));
  handlers->AddHandler(std::make_unique<BrowsingHistoryPolicyHandler>());
  handlers->AddHandler(std::make_unique<BrowsingDataLifetimePolicyHandler>(
      key::kClearBrowsingDataOnExitList,
      browsing_data::prefs::kClearBrowsingDataOnExitList, chrome_schema));
  handlers->AddHandler(std::make_unique<CopyPreventionSettingsPolicyHandler>(
      key::kCopyPreventionSettings,
      enterprise::content::kCopyPreventionSettings, chrome_schema));
  handlers->AddHandler(std::make_unique<DefaultDownloadDirPolicyHandler>());
  handlers->AddHandler(std::make_unique<DownloadDirPolicyHandler>());

  handlers->AddHandler(std::make_unique<headless::HeadlessModePolicyHandler>());
  handlers->AddHandler(
      std::make_unique<DownloadAutoOpenPolicyHandler>(chrome_schema));

  // Handlers for policies with embedded JSON strings. These handlers are very
  // lenient - as long as the root value is of the right type, they only display
  // warnings and never reject the policy value.

  handlers->AddHandler(std::make_unique<SimpleSchemaValidatingPolicyHandler>(
      key::kRegisteredProtocolHandlers,
      custom_handlers::prefs::kPolicyRegisteredProtocolHandlers, chrome_schema,
      SCHEMA_ALLOW_UNKNOWN,
      SimpleSchemaValidatingPolicyHandler::RECOMMENDED_ALLOWED,
      SimpleSchemaValidatingPolicyHandler::MANDATORY_PROHIBITED));

  handlers->AddHandler(std::make_unique<RestoreOnStartupPolicyHandler>());

  // WindowPlacement policies to be deprecated and replaced by WindowManagement.
  // crbug.com/1328581
  handlers->AddHandler(std::make_unique<SimpleDeprecatingPolicyHandler>(
      std::make_unique<SimplePolicyHandler>(
          key::kDefaultWindowPlacementSetting,
          prefs::kManagedDefaultWindowManagementSetting,
          base::Value::Type::INTEGER),
      std::make_unique<SimplePolicyHandler>(
          key::kDefaultWindowManagementSetting,
          prefs::kManagedDefaultWindowManagementSetting,
          base::Value::Type::INTEGER)));
  handlers->AddHandler(std::make_unique<SimpleDeprecatingPolicyHandler>(
      std::make_unique<SimplePolicyHandler>(
          key::kWindowPlacementAllowedForUrls,
          prefs::kManagedWindowManagementAllowedForUrls,
          base::Value::Type::LIST),
      std::make_unique<SimplePolicyHandler>(
          key::kWindowManagementAllowedForUrls,
          prefs::kManagedWindowManagementAllowedForUrls,
          base::Value::Type::LIST)));
  handlers->AddHandler(std::make_unique<SimpleDeprecatingPolicyHandler>(
      std::make_unique<SimplePolicyHandler>(
          key::kWindowPlacementBlockedForUrls,
          prefs::kManagedWindowManagementBlockedForUrls,
          base::Value::Type::LIST),
      std::make_unique<SimplePolicyHandler>(
          key::kWindowManagementBlockedForUrls,
          prefs::kManagedWindowManagementBlockedForUrls,
          base::Value::Type::LIST)));

  handlers->AddHandler(
      std::make_unique<enterprise_idle::IdleTimeoutPolicyHandler>());
  handlers->AddHandler(
      std::make_unique<enterprise_idle::IdleTimeoutActionsPolicyHandler>(
          chrome_schema));

  handlers->AddHandler(
      std::make_unique<content_settings::CookieSettingsPolicyHandler>());
  handlers->AddHandler(std::make_unique<ForceSafeSearchPolicyHandler>());
  handlers->AddHandler(std::make_unique<ForceYouTubeSafetyModePolicyHandler>());
  handlers->AddHandler(std::make_unique<HomepageLocationPolicyHandler>());
  handlers->AddHandler(std::make_unique<proxy_config::ProxyPolicyHandler>());
  handlers->AddHandler(std::make_unique<CloudOnlyPolicyChecker>(
      std::make_unique<proxy_config::ProxyOverrideRulesPolicyHandler>(
          chrome_schema)));
  handlers->AddHandler(std::make_unique<SecureDnsPolicyHandler>());
  handlers->AddHandler(std::make_unique<SimpleSchemaValidatingPolicyHandler>(
      key::kCertificateTransparencyEnforcementDisabledForUrls,
      certificate_transparency::prefs::kCTExcludedHosts, chrome_schema,
      SCHEMA_ALLOW_UNKNOWN,
      SimpleSchemaValidatingPolicyHandler::RECOMMENDED_PROHIBITED,
      SimpleSchemaValidatingPolicyHandler::MANDATORY_ALLOWED));
  handlers->AddHandler(std::make_unique<SimpleSchemaValidatingPolicyHandler>(
      key::kCertificateTransparencyEnforcementDisabledForCas,
      certificate_transparency::prefs::kCTExcludedSPKIs, chrome_schema,
      SCHEMA_ALLOW_UNKNOWN,
      SimpleSchemaValidatingPolicyHandler::RECOMMENDED_PROHIBITED,
      SimpleSchemaValidatingPolicyHandler::MANDATORY_ALLOWED));
  handlers->AddHandler(std::make_unique<SimpleSchemaValidatingPolicyHandler>(
      key::kHSTSPolicyBypassList, prefs::kHSTSPolicyBypassList, chrome_schema,
      SCHEMA_ALLOW_UNKNOWN,
      SimpleSchemaValidatingPolicyHandler::RECOMMENDED_PROHIBITED,
      SimpleSchemaValidatingPolicyHandler::MANDATORY_ALLOWED));

  handlers->AddHandler(std::make_unique<JavascriptPolicyHandler>());

  handlers->AddHandler(
      std::make_unique<ExplicitlyAllowedNetworkPortsPolicyHandler>());
  handlers->AddHandler(std::make_unique<HttpsOnlyModePolicyHandler>(
      prefs::kHttpsOnlyModeEnabled, prefs::kHttpsFirstModeIncognito,
      prefs::kHttpsFirstBalancedMode));

  handlers->AddHandler(std::make_unique<BrowsingDataLifetimePolicyHandler>(
      key::kBrowsingDataLifetime, browsing_data::prefs::kBrowsingDataLifetime,
      chrome_schema));

#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)

  handlers->AddHandler(std::make_unique<ThemeColorPolicyHandler>());

#endif  // BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)

  std::vector<std::unique_ptr<ConfigurationPolicyHandler>>
      signin_legacy_policies;
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN) || \
    BUILDFLAG(IS_LINUX)
  signin_legacy_policies.push_back(std::make_unique<SimplePolicyHandler>(
      key::kForceBrowserSignin, prefs::kForceBrowserSignin,
      base::Value::Type::BOOLEAN));

#endif  // BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN) ||
        // BUILDFLAG(IS_LINUX)
  signin_legacy_policies.push_back(std::make_unique<SimplePolicyHandler>(
      key::kSigninAllowed,
      prefs::kSigninAllowedOnNextStartup,
      base::Value::Type::BOOLEAN));
  handlers->AddHandler(std::make_unique<LegacyPoliciesDeprecatingPolicyHandler>(
      std::move(signin_legacy_policies),
      std::make_unique<BrowserSigninPolicyHandler>(chrome_schema)));

#if BUILDFLAG(IS_MAC)
  handlers->AddHandler(
      std::make_unique<enterprise_auth::ExtensibleEnterpriseSSOPolicyHandler>(
          chrome_schema));
#endif  // BUILDFLAG(IS_MAC)

// On most platforms, there is a legacy policy
// kUnsafelyTreatInsecureOriginAsSecure which has been replaced by
// kOverrideSecurityRestrictionsOnInsecureOrigin. The legacy policy was never
// supported on ChromeOS or Android, so on those platforms, simply use the new
// one.
#if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_ANDROID)
  handlers->AddHandler(std::make_unique<SecureOriginPolicyHandler>(
      key::kOverrideSecurityRestrictionsOnInsecureOrigin, chrome_schema));
#else
  std::vector<std::unique_ptr<ConfigurationPolicyHandler>>
      secure_origin_legacy_policy;
  secure_origin_legacy_policy.push_back(
      std::make_unique<SecureOriginPolicyHandler>(
          key::kUnsafelyTreatInsecureOriginAsSecure, chrome_schema));
  handlers->AddHandler(std::make_unique<LegacyPoliciesDeprecatingPolicyHandler>(
      std::move(secure_origin_legacy_policy),
      std::make_unique<SecureOriginPolicyHandler>(
          key::kOverrideSecurityRestrictionsOnInsecureOrigin, chrome_schema)));

  handlers->AddHandler(std::make_unique<DiskCacheDirPolicyHandler>());

  handlers->AddHandler(std::make_unique<FileSelectionDialogsPolicyHandler>());

#endif  // !BUILDFLAG(IS_CHROMEOS) && !BUILDFLAG(IS_ANDROID)

#if BUILDFLAG(ENABLE_SPELLCHECK)
#if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_WIN)
  handlers->AddHandler(std::make_unique<SpellcheckLanguagePolicyHandler>());
  handlers->AddHandler(
      std::make_unique<SpellcheckLanguageBlocklistPolicyHandler>(
          key::kSpellcheckLanguageBlocklist));
#endif  // BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_WIN)
#endif  // BUILDFLAG(ENABLE_SPELLCHECK)

  handlers->AddHandler(std::make_unique<URLSchemeListPolicyHandler>(
      key::kAllHttpAuthSchemesAllowedForOrigins,
      prefs::kAllHttpAuthSchemesAllowedForOrigins));

  handlers->AddHandler(std::make_unique<SimpleDeprecatingPolicyHandler>(
      /*legacy_policy_handler=*/std::make_unique<
          first_party_sets::FirstPartySetsOverridesPolicyHandler>(
          key::kFirstPartySetsOverrides, chrome_schema),
      /*new_policy_handler=*/std::make_unique<
          first_party_sets::FirstPartySetsOverridesPolicyHandler>(
          key::kRelatedWebsiteSetsOverrides, chrome_schema)));

  handlers->AddHandler(std::make_unique<SimpleDeprecatingPolicyHandler>(
      /*legacy_policy_handler=*/std::make_unique<SimplePolicyHandler>(
          key::kFirstPartySetsEnabled,
          prefs::kPrivacySandboxRelatedWebsiteSetsEnabled,
          base::Value::Type::BOOLEAN),
      /*new_policy_handler=*/std::make_unique<SimplePolicyHandler>(
          key::kRelatedWebsiteSetsEnabled,
          prefs::kPrivacySandboxRelatedWebsiteSetsEnabled,
          base::Value::Type::BOOLEAN)));

  handlers->AddHandler(std::make_unique<BatterySaverPolicyHandler>());

  return handlers;
}

}  // namespace policy
