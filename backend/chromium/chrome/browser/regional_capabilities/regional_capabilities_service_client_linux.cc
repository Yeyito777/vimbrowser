// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/regional_capabilities/regional_capabilities_service_client_linux.h"

#include <memory>

#include "base/functional/callback.h"
#include "base/strings/string_util.h"
#include "chrome/browser/regional_capabilities/regional_capabilities_service_client.h"
#include "components/country_codes/country_codes.h"
#include "components/variations/service/country_codes.h"

using ::country_codes::CountryId;

namespace regional_capabilities {

RegionalCapabilitiesServiceClientLinux::RegionalCapabilitiesServiceClientLinux(
    const variations::CountryCodes* countries)
    : RegionalCapabilitiesServiceClient(countries),
      variations_permanent_country_id_(
          countries
              ? CountryId(base::ToUpperASCII(
                    countries->permanent))
              : CountryId()) {}

RegionalCapabilitiesServiceClientLinux::
    ~RegionalCapabilitiesServiceClientLinux() = default;

void RegionalCapabilitiesServiceClientLinux::FetchCountryId(
    CountryIdCallback on_country_id_fetched) {
  std::move(on_country_id_fetched).Run(variations_permanent_country_id_);
}

}  // namespace regional_capabilities
