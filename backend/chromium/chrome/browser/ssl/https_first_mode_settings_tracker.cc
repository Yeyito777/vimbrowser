// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ssl/https_first_mode_settings_tracker.h"

#include <string_view>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/json/values_util.h"
#include "base/metrics/histogram_functions.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/default_clock.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ssl/chrome_security_blocking_page_factory.h"
#include "chrome/browser/ssl/https_upgrades_interceptor.h"
#include "chrome/browser/ssl/https_upgrades_util.h"
#include "chrome/common/chrome_features.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/security_interstitials/content/https_only_mode_blocking_page.h"
#include "components/security_interstitials/content/stateful_ssl_host_state_delegate.h"
#include "components/site_engagement/content/site_engagement_service.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "net/base/url_util.h"
#include "third_party/blink/public/mojom/site_engagement/site_engagement.mojom.h"


// Minimum score of an HTTPS origin to enable HFM on its hostname.
constexpr int kHttpsAddThreshold = 80;

// Maximum score of an HTTP origin to enable HFM on its hostname.
constexpr int kHttpsRemoveThreshold = 75;

// If HTTPS score goes below kHttpsRemoveThreshold or HTTP score goes above
// kHttpRemoveThreshold, disable HFM on this hostname.
constexpr int kHttpAddThreshold = 1;
constexpr int kHttpRemoveThreshold = 5;

namespace {

using security_interstitials::https_only_mode::SiteEngagementHeuristicState;

const char kHttpsFirstModeServiceName[] = "HttpsFirstModeService";

// We don't need to protect this with a lock since it's only set while
// single-threaded in tests.
base::Clock* g_clock = nullptr;

base::Clock* GetClock() {
  return g_clock ? g_clock : base::DefaultClock::GetInstance();
}

// Returns the HTTP URL from `http_url` using the test port numbers, if any.
// TODO(crbug.com/40904694): Refactor and merge with UpgradeUrlToHttps().
GURL GetHttpUrlFromHttps(const GURL& https_url) {
  DCHECK(https_url.SchemeIsCryptographic());

  // Replace scheme with HTTP.
  GURL::Replacements upgrade_url;
  upgrade_url.SetSchemeStr(url::kHttpScheme);

  // For tests that use the EmbeddedTestServer, the server's port needs to be
  // specified as it can't use the default ports.
  int http_port_for_testing = HttpsUpgradesInterceptor::GetHttpPortForTesting();
  // `port_str` must be in scope for the call to ReplaceComponents() below.
  const std::string port_str = base::NumberToString(http_port_for_testing);
  if (http_port_for_testing) {
    // Only reached in testing, where the original URL will always have a
    // non-default port. One of the tests navigates to Google support pages, so
    // exclude that.
    // TODO(crbug.com/40904694): Remove this exception.
    if (https_url != GURL(security_interstitials::HttpsOnlyModeBlockingPage::
                              kLearnMoreLink)) {
      DCHECK(!https_url.GetPort().empty());
      upgrade_url.SetPortStr(port_str);
    }
  }

  return https_url.ReplaceComponents(upgrade_url);
}

std::unique_ptr<KeyedService> BuildService(content::BrowserContext* context) {
  Profile* profile = Profile::FromBrowserContext(context);
  return std::make_unique<HttpsFirstModeService>(profile, GetClock());
}

}  // namespace

HttpsFirstModeService::HttpsFirstModeService(Profile* profile,
                                             base::Clock* clock)
    : profile_(profile), clock_(clock) {
  pref_change_registrar_.Init(profile_->GetPrefs());
  // Using base::Unretained() here is safe as the PrefChangeRegistrar is owned
  // by `this`.
  pref_change_registrar_.Add(
      prefs::kHttpsOnlyModeEnabled,
      base::BindRepeating(&HttpsFirstModeService::OnHttpsFirstModePrefChanged,
                          base::Unretained(this)));
  pref_change_registrar_.Add(
      prefs::kHttpsFirstBalancedMode,
      base::BindRepeating(&HttpsFirstModeService::OnHttpsFirstModePrefChanged,
                          base::Unretained(this)));

  HttpsFirstModeSetting setting = GetCurrentSetting();
  base::UmaHistogramEnumeration(
      "Security.HttpsFirstMode.SettingEnabledAtStartup2", setting);

  content::GetUIThreadTaskRunner({base::TaskPriority::BEST_EFFORT})
      ->PostTask(FROM_HERE, base::BindOnce(&HttpsFirstModeService::AfterStartup,
                                           weak_factory_.GetWeakPtr()));
}

void HttpsFirstModeService::AfterStartup() {
  MaybeEnableHttpsFirstModeForEngagedSites(base::OnceClosure());
}

HttpsFirstModeService::~HttpsFirstModeService() = default;

void HttpsFirstModeService::OnHttpsFirstModePrefChanged() {
  // Reset the HTTP allowlist and HTTPS enforcelist when the pref changes.
  // A user going from HTTPS-Upgrades to HTTPS-First Mode shouldn't inherit the
  // set of allowlisted sites (or vice versa).
  StatefulSSLHostStateDelegate* state =
      static_cast<StatefulSSLHostStateDelegate*>(
          profile_->GetSSLHostStateDelegate());
  state->ClearHttpsOnlyModeAllowlist();
  state->ClearHttpsEnforcelist();

  // Since the user modified the UI pref, explicitly disable any automatic
  // HTTPS-First Mode heuristic.
  profile_->GetPrefs()->SetBoolean(prefs::kHttpsOnlyModeAutoEnabled, false);
}

void HttpsFirstModeService::MaybeEnableHttpsFirstModeForEngagedSites(
    base::OnceClosure done_callback) {
  // If HFM or the auto-enable prefs were previously set, do not modify HFM
  // status.
  if (MustDisableSiteEngagementHeuristic(profile_) ||
      profile_->GetPrefs()->HasPrefPath(prefs::kHttpsOnlyModeEnabled) ||
      profile_->GetPrefs()->HasPrefPath(prefs::kHttpsFirstBalancedMode) ||
      profile_->GetPrefs()->HasPrefPath(prefs::kHttpsOnlyModeAutoEnabled)) {
    if (!done_callback.is_null()) {
      std::move(done_callback).Run();
    }
    return;
  }
  // Consider amending the SiteEngagementService API to take a callback so we
  // can exactly retrieve all the origins with score >= kHttpsAddThreshold.
  DCHECK_GE(kHttpsAddThreshold,
            site_engagement::SiteEngagementScore::GetHighEngagementBoundary());
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::TaskPriority::USER_BLOCKING,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(
          &site_engagement::SiteEngagementService::GetAllDetailsInBackground,
          clock_->Now(),
          base::WrapRefCounted(
              HostContentSettingsMapFactory::GetForProfile(profile_)),
          site_engagement::SiteEngagementService::URLSets::HTTP,
          blink::mojom::EngagementLevel::HIGH),
      base::BindOnce(&HttpsFirstModeService::ProcessEngagedSitesList,
                     weak_factory_.GetWeakPtr(), std::move(done_callback)));
}

void HttpsFirstModeService::ProcessEngagedSitesList(
    base::OnceClosure done_callback,
    const std::vector<site_engagement::mojom::SiteEngagementDetails>& details) {
  StatefulSSLHostStateDelegate* state =
      static_cast<StatefulSSLHostStateDelegate*>(
          profile_->GetSSLHostStateDelegate());
  // StatefulSSLHostStateDelegate can be null during tests. In that case, we
  // can't save the site setting.
  if (!state) {
    return;
  }
  auto* engagement_service =
      site_engagement::SiteEngagementService::Get(profile_);

  // If a non-unique hostname is in the enforcement list, it must have been
  // added by a previous version of Chrome, so remove it. Otherwise, ignore
  // non-unique hostnames.
  //
  // Complete Enforcement logic:
  // - Enforce on non-enforced (unique) hosts whose https score >=
  //   kHttpsAddThreshold and http score <= kHttpAddThreshold and have empty /
  //   default ports. We do this via tracking https origins in `details` which
  //   tracks highly engaged sites.
  // - Stop enforcing on enforced hosts whose https score <=
  //   kHttpsRemoveThreshold OR http score >= kHttpRemoveThreshold OR have non
  //   unique host names. We do this via the existing enforced sites in
  //   `GetHttpsEnforcedHosts`.

  content::StoragePartition* partition = profile_->GetDefaultStoragePartition();
  std::set<GURL> enabled_origins = state->GetHttpsEnforcedHosts(partition);

  // Enable highly engaged https origins.
  for (const site_engagement::mojom::SiteEngagementDetails& detail : details) {
    const GURL& origin = detail.origin;
    DCHECK(origin.SchemeIsHTTPOrHTTPS());
    DCHECK_GE(
        detail.total_score,
        site_engagement::SiteEngagementScore::GetHighEngagementBoundary());
    if (origin.SchemeIsCryptographic() && origin.port().empty() &&
        detail.total_score >= kHttpsAddThreshold &&
        engagement_service->GetScore(GetHttpUrlFromHttps(origin)) <=
            kHttpAddThreshold &&
        !enabled_origins.contains(origin) &&
        !net::IsHostnameNonUnique(origin.host())) {
      state->SetHttpsEnforcementForHost(origin.GetHost(), /*enforced=*/true,
                                        partition);
    }
  }

  // Disable low engaged origins that are already enabled.
  for (const GURL& origin : enabled_origins) {
    DCHECK(state->IsHttpsEnforcedForUrl(origin, partition));
    DCHECK(origin.SchemeIsCryptographic());
    DCHECK(origin.SchemeIsHTTPOrHTTPS());
    DCHECK(origin.port().empty());
    DCHECK(state->IsHttpsEnforcedForUrl(origin, partition));
    if (engagement_service->GetScore(origin) <= kHttpsRemoveThreshold ||
        engagement_service->GetScore(GetHttpUrlFromHttps(origin)) >=
            kHttpRemoveThreshold ||
        net::IsHostnameNonUnique(origin.host())) {
      state->SetHttpsEnforcementForHost(origin.GetHost(), /*enforced=*/false,
                                        partition);
    }
  }

  if (!done_callback.is_null()) {
    std::move(done_callback).Run();
  }
}

HttpsFirstModeSetting HttpsFirstModeService::GetCurrentSetting() const {

  if (profile_->GetPrefs()->GetBoolean(prefs::kHttpsOnlyModeEnabled)) {
    return HttpsFirstModeSetting::kEnabledFull;
  }
  if (IsBalancedModeEnabled(profile_->GetPrefs())) {
    return HttpsFirstModeSetting::kEnabledBalanced;
  }
  return HttpsFirstModeSetting::kDisabled;
}

bool HttpsFirstModeService::UpdatePrefs(
    const HttpsFirstModeSetting& selection) {
  if (selection != HttpsFirstModeSetting::kDisabled &&
      selection != HttpsFirstModeSetting::kEnabledBalanced &&
      selection != HttpsFirstModeSetting::kEnabledFull) {
    return false;
  }

  // Update both HTTPS-First Mode preferences to match the selection.
  //
  // Note that the HttpsFirstModeSetting::kEnabledBalanced is not available by
  // default. If the feature flag is disabled, then the kEnabledFull and
  // kDisabled settings will only be mapped to the kHttpsOnlyModeEnabled pref.
  //
  // Note: The Security.HttpsFirstMode.SettingChanged* histograms are logged
  // here instead of in HttpsFirstModeService::OnHttpsFirstModePrefChanged()
  // because this will fire the pref observer _twice_, so logging the histogram
  // in the pref observer would cause double counting.
  switch (selection) {
    case HttpsFirstModeSetting::kDisabled:
      base::UmaHistogramEnumeration("Security.HttpsFirstMode.SettingChanged2",
                                    HttpsFirstModeSetting::kDisabled);
      profile_->GetPrefs()->SetBoolean(prefs::kHttpsOnlyModeEnabled, false);
      profile_->GetPrefs()->SetBoolean(prefs::kHttpsFirstBalancedMode, false);
      break;
    case HttpsFirstModeSetting::kEnabledBalanced:
      base::UmaHistogramEnumeration("Security.HttpsFirstMode.SettingChanged2",
                                    HttpsFirstModeSetting::kEnabledBalanced);
      profile_->GetPrefs()->SetBoolean(prefs::kHttpsOnlyModeEnabled, false);
      profile_->GetPrefs()->SetBoolean(prefs::kHttpsFirstBalancedMode, true);
      break;
    case HttpsFirstModeSetting::kEnabledFull:
      base::UmaHistogramEnumeration("Security.HttpsFirstMode.SettingChanged2",
                                    HttpsFirstModeSetting::kEnabledFull);
      profile_->GetPrefs()->SetBoolean(prefs::kHttpsOnlyModeEnabled, true);
      profile_->GetPrefs()->SetBoolean(prefs::kHttpsFirstBalancedMode, false);
      break;
  }
  return true;
}

void HttpsFirstModeService::SetClockForTesting(base::Clock* clock) {
  clock_ = clock;
}

// static
HttpsFirstModeService* HttpsFirstModeServiceFactory::GetForProfile(
    Profile* profile) {
  return static_cast<HttpsFirstModeService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
HttpsFirstModeServiceFactory* HttpsFirstModeServiceFactory::GetInstance() {
  return base::Singleton<HttpsFirstModeServiceFactory>::get();
}

// static
BrowserContextKeyedServiceFactory::TestingFactory
HttpsFirstModeServiceFactory::GetDefaultFactoryForTesting() {
  return base::BindRepeating(&BuildService);
}

HttpsFirstModeServiceFactory::HttpsFirstModeServiceFactory()
    : ProfileKeyedServiceFactory(
          kHttpsFirstModeServiceName,
          // Don't create a service for non-regular profiles. This includes
          // Incognito (which uses the settings of the main profile) and Guest
          // Mode.
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOriginalOnly)
              // TODO(crbug.com/41488885): Check if this service is needed for
              // Ash Internals.
              .WithAshInternals(ProfileSelection::kOriginalOnly)
              .Build()) {
}

HttpsFirstModeServiceFactory::~HttpsFirstModeServiceFactory() = default;

std::unique_ptr<KeyedService>
HttpsFirstModeServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return BuildService(context);
}

// static
base::Clock* HttpsFirstModeServiceFactory::SetClockForTesting(
    base::Clock* clock) {
  return std::exchange(g_clock, clock);
}
