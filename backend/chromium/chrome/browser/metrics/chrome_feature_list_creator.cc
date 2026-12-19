// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/metrics/chrome_feature_list_creator.h"

#include <stdlib.h>

#include <vector>

#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/logging.h"
#include "base/memory/scoped_refptr.h"
#include "base/metrics/field_trial.h"
#include "base/metrics/histogram_functions.h"
#include "base/path_service.h"
#include "base/time/default_clock.h"
#include "base/time/default_tick_clock.h"
#include "base/time/time.h"
#include "base/trace_event/trace_event.h"
#include "chrome/browser/about_flags.h"
#include "chrome/browser/devtools/features.h"
#include "chrome/browser/enterprise/browser_management/management_service_factory.h"
#include "chrome/browser/first_run/first_run.h"
#include "chrome/browser/prefs/browser_prefs.h"
#include "chrome/browser/prefs/chrome_pref_service_factory.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/installer/util/initial_preferences.h"
#include "components/content_settings/core/common/features.h"
#include "components/network_time/network_time_tracker.h"
#include "components/prefs/json_pref_store.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/privacy_sandbox/privacy_sandbox_features.h"
#include "components/variations/field_trial_config/field_trial_util.h"
#include "components/variations/variations_crash_keys.h"
#include "components/variations/variations_switches.h"
#include "components/webui/flags/pref_service_flags_storage.h"
#include "content/public/common/content_switch_dependent_feature_overrides.h"
#include "content/public/common/content_switches.h"
#include "services/network/public/cpp/network_switches.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "ui/base/resource/resource_bundle.h"

#if BUILDFLAG(IS_LINUX)
#include "base/environment.h"
#include "base/nix/xdg_util.h"
#include "ui/base/ui_base_features.h"
#endif

namespace {

// Returns a list of extra switch-dependent feature overrides to be applied
// during FeatureList initialization. Combines the overrides defined at the
// content layer with additional chrome layer overrides. The overrides
// specified in this list each cause a feature's state to be overridden based on
// the presence of a command line switch.
std::vector<base::FeatureList::FeatureOverrideInfo>
GetSwitchDependentFeatureOverrides(const base::CommandLine& command_line) {
  std::vector<base::FeatureList::FeatureOverrideInfo> overrides =
      content::GetSwitchDependentFeatureOverrides(command_line);

  // Describes a switch-dependent override. See also content layer overrides.
  struct SwitchDependentFeatureOverrideInfo {
    // Switch that the override depends upon. The override will be registered if
    // this switch is present.
    const char* switch_name;
    // Feature to override.
    const std::reference_wrapper<const base::Feature> feature;
    // State to override the feature with.
    base::FeatureList::OverrideState override_state;
  } chrome_layer_override_info[] = {
      // Override for --privacy-sandbox-ads-apis.
      {switches::kEnablePrivacySandboxAdsApis,
       std::cref(privacy_sandbox::kOverridePrivacySandboxSettingsLocalTesting),
       base::FeatureList::OVERRIDE_ENABLE_FEATURE},
      // Override for --devtools-greendev-ui.
      {switches::kEnableDevToolsGreenDevUi,
       std::cref(features::kDevToolsGreenDevUi),
       base::FeatureList::OVERRIDE_ENABLE_FEATURE},
  };

  for (const auto& info : chrome_layer_override_info) {
    if (command_line.HasSwitch(info.switch_name)) {
      overrides.emplace_back(info.feature, info.override_state);
    }
  }
  return overrides;
}

}  // namespace

// static
ChromeFeatureListCreator* ChromeFeatureListCreator::GetInstance() {
  static base::NoDestructor<ChromeFeatureListCreator> instance;
  return instance.get();
}

ChromeFeatureListCreator::~ChromeFeatureListCreator() = default;

void ChromeFeatureListCreator::CreateFeatureList() {
  CreatePrefService();
  ConvertFlagsToSwitches();
  SetupInitialPrefs();
  InstallFeatureList();
}

void ChromeFeatureListCreator::SetApplicationLocale(const std::string& locale) {
  actual_locale_ = locale;
}

std::unique_ptr<PrefService> ChromeFeatureListCreator::TakePrefService() {
  return std::move(local_state_);
}

std::unique_ptr<policy::ChromeBrowserPolicyConnector>
ChromeFeatureListCreator::TakeChromeBrowserPolicyConnector() {
  return std::move(browser_policy_connector_);
}

std::unique_ptr<network_time::NetworkTimeTracker>
ChromeFeatureListCreator::TakeNetworkTimeTracker() {
  CHECK(network_time_tracker_);
  return std::move(network_time_tracker_);
}

#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_CHROMEOS)
std::unique_ptr<installer::InitialPreferences>
ChromeFeatureListCreator::TakeInitialPrefs() {
  return std::move(installer_initial_prefs_);
}
#endif

ChromeFeatureListCreator::ChromeFeatureListCreator() {
  CreateNetworkTimeTracker();
}

void ChromeFeatureListCreator::CreatePrefService() {
  base::FilePath local_state_file;
  bool result =
      base::PathService::Get(chrome::FILE_LOCAL_STATE, &local_state_file);
  DCHECK(result);


  auto pref_registry = base::MakeRefCounted<PrefRegistrySimple>();
  RegisterLocalState(pref_registry.get());

  browser_policy_connector_ =
      std::make_unique<policy::ChromeBrowserPolicyConnector>();

  // ManagementService needs Local State but creating local state needs
  // ManagementService, instantiate the underlying PrefStore early and share it
  // between both.
  auto local_state_pref_store =
      base::MakeRefCounted<JsonPrefStore>(local_state_file);

  // Try and read the local state prefs, if it succeeds, use it as the
  // ManagementService's cache.
  if (local_state_pref_store->ReadPrefs() ==
      JsonPrefStore::PREF_READ_ERROR_NONE) {
    auto* platform_management_service =
        policy::ManagementServiceFactory::GetForPlatform();
    platform_management_service->UsePrefStoreAsCache(local_state_pref_store);
  }

  local_state_ = chrome_prefs::CreateLocalState(
      local_state_file, local_state_pref_store,
      browser_policy_connector_->GetPolicyService(), std::move(pref_registry),
      browser_policy_connector_.get());

  // Apply local test policies from the kLocalTestPoliciesForNextStartup pref if
  // there are any.
  browser_policy_connector_->MaybeApplyLocalTestPolicies(local_state_.get());
}

void ChromeFeatureListCreator::ConvertFlagsToSwitches() {
  // Convert active flags into switches. This needs to be done before
  // ui::ResourceBundle::InitSharedInstanceWithLocale as some loaded resources
  // are affected by experiment flags (--touch-optimized-ui in particular).
  DCHECK(!ui::ResourceBundle::HasSharedInstance());
  TRACE_EVENT0("startup", "ChromeFeatureListCreator::ConvertFlagsToSwitches");

  flags_ui::PrefServiceFlagsStorage flags_storage(local_state_.get());

  about_flags::ConvertFlagsToSwitches(&flags_storage,
                                      base::CommandLine::ForCurrentProcess(),
                                      flags_ui::kAddSentinels);
}

void ChromeFeatureListCreator::CreateNetworkTimeTracker() {
  // The NetworkTimeTracker is needed before the PrefService and
  // URLLoaderFactory can be fully initialized, so we only partially create it
  // now (we pass nullptr for both values). The PrefService and URLLoaderFactory
  // will be provided later, via the Initialize() method invoked by the
  // BrowserProcessImpl constructor.
  network_time_tracker_ = std::make_unique<network_time::NetworkTimeTracker>(
      std::make_unique<base::DefaultClock>(),
      std::make_unique<base::DefaultTickClock>(),
      /*pref_service=*/nullptr,
      /*url_loader_factory=*/nullptr,
      /*network_time_pref_delegate=*/std::nullopt);
  CHECK(!network_time_tracker_->is_initialized());
}

void ChromeFeatureListCreator::InstallFeatureList() {
  // Child processes inherit trials and feature overrides from this list.
  // Tests may already have installed a ScopedFeatureList.
  if (!base::FieldTrialList::GetInstance()) {
    static base::NoDestructor<base::FieldTrialList> trials;
  }
  const auto& command = *base::CommandLine::ForCurrentProcess();
  if (command.HasSwitch(switches::kEnableBenchmarking)) {
    base::FieldTrial::EnableBenchmarking();
  }
  if (command.HasSwitch(variations::switches::kForceFieldTrialParams) &&
      !variations::AssociateParamsFromString(command.GetSwitchValueASCII(
          variations::switches::kForceFieldTrialParams))) {
    LOG(ERROR) << "Invalid --force-fieldtrial-params. Percent-encode %:/., "
                  "in parameter values.";
    exit(EXIT_FAILURE);
  }
  if (command.HasSwitch(switches::kForceFieldTrials) &&
      !base::FieldTrialList::CreateTrialsFromString(
          command.GetSwitchValueASCII(switches::kForceFieldTrials))) {
    LOG(ERROR) << "Invalid --force-fieldtrials.";
    exit(EXIT_FAILURE);
  }

  auto feature_list = std::make_unique<base::FeatureList>();
  flags_ui::PrefServiceFlagsStorage storage(local_state_.get());
  about_flags::RegisterAllFeatureVariationParameters(&storage, feature_list.get());

  // Explicit switches take precedence over switch-dependent platform defaults.
  feature_list->InitFromCommandLine(
      command.GetSwitchValueASCII(switches::kEnableFeatures),
      command.GetSwitchValueASCII(switches::kDisableFeatures));
  feature_list->RegisterExtraFeatureOverrides(
      GetSwitchDependentFeatureOverrides(command));
#if BUILDFLAG(IS_LINUX)
  if (base::Environment::Create()->GetVar(base::nix::kXdgSessionTypeEnvVar) ==
      "wayland") {
    feature_list->RegisterExtraFeatureOverrides(
        {{std::cref(features::kEyeDropper),
          base::FeatureList::OVERRIDE_DISABLE_FEATURE}},
        /*replace_use_default_overrides=*/true);
  }
#endif
  base::FeatureList::SetInstance(std::move(feature_list));
  variations::InitCrashKeys();
}

void ChromeFeatureListCreator::SetupInitialPrefs() {
// Android does first run in Java instead of native.
// ChromeOS has its own out-of-box-experience code.
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_CHROMEOS)
  // On first run, we need to process the predictor preferences before the
  // browser's profile_manager object is created, but after ResourceBundle
  // is initialized.
  // If the user specifies an initial preferences file, it is assumed that
  // they want to reset the preferences regardless of whether it's the
  // first run.
  if (!first_run::IsChromeFirstRun()) {
    return;
  }

  installer_initial_prefs_ = first_run::LoadInitialPrefs();
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_CHROMEOS)
}
