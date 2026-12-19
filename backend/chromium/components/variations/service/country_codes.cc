// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/variations/service/country_codes.h"

#include "base/command_line.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "components/country_codes/country_codes.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/variations/pref_names.h"
#include "components/variations/variations_switches.h"
#include "components/version_info/version_info.h"

namespace variations {

CountryCodes::CountryCodes(const PrefService& local_state) {
  latest = base::ToLowerASCII(
      base::CommandLine::ForCurrentProcess()->GetSwitchValueASCII(
          switches::kVariationsOverrideCountry));
  if (!latest.empty()) {
    permanent = latest;
    return;
  }

  latest = local_state.GetString(prefs::kVariationsCountry);
  permanent = local_state.GetString(prefs::kVariationsPermanentOverriddenCountry);
  if (!permanent.empty()) {
    return;
  }

  // A permanent country is pinned for the lifetime of one browser version.
  const auto& stored =
      local_state.GetList(prefs::kVariationsPermanentConsistencyCountry);
  if (stored.size() == 2 && stored[0].is_string() &&
      stored[0].GetString() == version_info::GetVersionNumber() &&
      stored[1].is_string() && !stored[1].GetString().empty()) {
    permanent = stored[1].GetString();
  } else {
    permanent = latest;
  }
}

void CountryCodes::RegisterPrefs(PrefRegistrySimple* registry) {
  registry->RegisterStringPref(prefs::kVariationsCountry, std::string());
  registry->RegisterStringPref(prefs::kVariationsPermanentOverriddenCountry,
                               std::string());
  registry->RegisterListPref(prefs::kVariationsPermanentConsistencyCountry);
}

std::string GetCurrentCountryCode(const CountryCodes* countries) {
  if (countries && !countries->permanent.empty()) {
    return countries->permanent;
  }
  return std::string(country_codes::GetCurrentCountryID().CountryCode());
}

}  // namespace variations
