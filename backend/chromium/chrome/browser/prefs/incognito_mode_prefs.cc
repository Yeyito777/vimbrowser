// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/prefs/incognito_mode_prefs.h"

#include <stdint.h>

#include "base/command_line.h"
#include "base/logging.h"
#include "build/build_config.h"
#include "chrome/browser/defaults.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/common/pref_names.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"



using policy::IncognitoModeAvailability;

// static
const IncognitoModeAvailability IncognitoModePrefs::kDefaultAvailability =
    policy::IncognitoModeAvailability::kEnabled;

// static
bool IncognitoModePrefs::IntToAvailability(
    int in_value,
    IncognitoModeAvailability* out_value) {
  if (in_value < 0 ||
      in_value >= static_cast<int>(IncognitoModeAvailability::kNumTypes)) {
    *out_value = kDefaultAvailability;
    return false;
  }
  *out_value = static_cast<IncognitoModeAvailability>(in_value);
  return true;
}

// static
IncognitoModeAvailability IncognitoModePrefs::GetAvailability(
    const PrefService* pref_service) {
  return GetAvailabilityInternal(pref_service, CHECK_PARENTAL_CONTROLS);
}

// static
void IncognitoModePrefs::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(
      policy::policy_prefs::kIncognitoModeAvailability,
      static_cast<int>(kDefaultAvailability));
}

// static
bool IncognitoModePrefs::ArePlatformParentalControlsEnabled() {
  return false;
}

// static
IncognitoModeAvailability IncognitoModePrefs::GetAvailabilityInternal(
    const PrefService* pref_service,
    GetAvailabilityMode mode) {
  DCHECK(pref_service);
  int pref_value = pref_service->GetInteger(
      policy::policy_prefs::kIncognitoModeAvailability);
  IncognitoModeAvailability result = kDefaultAvailability;
  bool valid = IntToAvailability(pref_value, &result);
  DCHECK(valid);
  if (result != IncognitoModeAvailability::kDisabled &&
      mode == CHECK_PARENTAL_CONTROLS && ArePlatformParentalControlsEnabled()) {
    if (result == IncognitoModeAvailability::kForced) {
      LOG(ERROR) << "Ignoring FORCED incognito. Parental control logging on";
    }
    return IncognitoModeAvailability::kDisabled;
  }
  return result;
}

