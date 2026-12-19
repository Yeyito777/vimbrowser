// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VARIATIONS_SERVICE_COUNTRY_CODES_H_
#define COMPONENTS_VARIATIONS_SERVICE_COUNTRY_CODES_H_

#include <string>

class PrefRegistrySimple;
class PrefService;

namespace variations {

// Read once at startup. Country-dependent browser settings still honor local
// overrides and values saved by earlier builds. No network lookup is made.
struct CountryCodes {
  explicit CountryCodes(const PrefService& local_state);
  static void RegisterPrefs(PrefRegistrySimple* registry);

  std::string latest;
  std::string permanent;
};

// Features which historically used an OS fallback may opt into it here.
std::string GetCurrentCountryCode(const CountryCodes* countries);

}  // namespace variations

#endif  // COMPONENTS_VARIATIONS_SERVICE_COUNTRY_CODES_H_
