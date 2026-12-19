// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/containers/fixed_flat_set.h"
#include "base/metrics/histogram_functions.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/privacy_sandbox/privacy_sandbox_countries.h"
#include "components/privacy_sandbox/privacy_sandbox_features.h"
#include "components/variations/service/country_codes.h"

namespace {

/**
 * Retrieves the latest country code from the variations service.
 *
 * Returns an empty string if the variations service is not available.
 */
std::string GetLatestCountry(
    const variations::CountryCodes* countries) {
  if (!countries) {
    return "";
  }
  return countries->latest;
}

/**
 * Retrieves the stored permanent country code from the variations service.
 *
 * Returns an empty string if the variations service is not available.
 */
std::string GetStoredPermanentCountry(
    const variations::CountryCodes* countries) {
  if (!countries) {
    return "";
  }
  return countries->permanent;
}

constexpr auto kPrivacySandboxConsentCountries =
    base::MakeFixedFlatSet<std::string_view>({
        "gb", "at", "ax", "be", "bg", "bl", "ch", "cy", "cz", "de", "dk",
        "ee", "es", "fi", "fr", "gf", "gg", "gi", "gp", "gr", "hr", "hu",
        "ie", "is", "it", "je", "ke", "li", "lt", "lu", "lv", "mf", "mt",
        "mq", "nc", "nl", "no", "pf", "pl", "pm", "pt", "qa", "re", "ro",
        "se", "si", "sk", "sj", "tf", "va", "wf", "yt",
    });

class PrivacySandboxCountriesImpl : public PrivacySandboxCountries {
 public:
  bool IsConsentCountry() override {
    CHECK(g_browser_process);
    return kPrivacySandboxConsentCountries.contains(
        GetStoredPermanentCountry(g_browser_process->country_codes()));
  }

  bool IsRestOfWorldCountry() override {
    CHECK(g_browser_process);
    base::UmaHistogramBoolean(
        "PrivacySandbox.NoticeRequirement.IsVariationServiceReady",
        g_browser_process->country_codes() != nullptr);
    std::string country =
        GetStoredPermanentCountry(g_browser_process->country_codes());
    base::UmaHistogramBoolean(
        "PrivacySandbox.NoticeRequirement.IsVariationCountryEmpty",
        country.empty());
    return !country.empty() &&
           !kPrivacySandboxConsentCountries.contains(country);
  }

  bool IsLatestCountryChina() override {
    CHECK(g_browser_process);
    return GetLatestCountry(g_browser_process->country_codes()) == "cn";
  }
};

}  // namespace

raw_ptr<PrivacySandboxCountries> GetSingletonPrivacySandboxCountries() {
  static PrivacySandboxCountriesImpl instance;
  return &instance;
}
