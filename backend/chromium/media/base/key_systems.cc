// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "media/base/key_systems.h"

#include <optional>
#include <string>

#include "media/cdm/clear_key_cdm_common.h"
#include "third_party/widevine/cdm/widevine_cdm_common.h"

namespace media {

namespace {
// These names are used by UMA. Do not change them!
const char kUnknownKeySystemNameForUMA[] = "Unknown";
const char kSoftwareSecureForUMA[] = "SoftwareSecure";

}  // namespace

std::string GetKeySystemNameForUMA(const std::string& key_system,
                                   bool with_robustness) {
  // Here we maintain a short list of known key systems to facilitate UMA
  // reporting. Mentioned key systems are not necessarily supported by
  // the current platform.

  if (key_system == kWidevineKeySystem) {
    std::string key_system_name = kWidevineKeySystemNameForUMA;
    if (with_robustness) {
      key_system_name += ".";
      key_system_name += kSoftwareSecureForUMA;
    }
    return key_system_name;
  }


  // For Clear Key and unknown key systems we don't to differentiate between
  // software and hardware security.

  if (key_system == kClearKeyKeySystem) {
    return kClearKeyKeySystemNameForUMA;
  }

  return kUnknownKeySystemNameForUMA;
}

}  // namespace media
