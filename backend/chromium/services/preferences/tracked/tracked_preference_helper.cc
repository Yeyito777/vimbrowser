// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/preferences/tracked/tracked_preference_helper.h"

#include "base/check.h"
#include "base/metrics/histogram.h"
#include "base/metrics/histogram_macros.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "services/preferences/public/cpp/tracked/tracked_preference_histogram_names.h"

using ValueState =
    prefs::mojom::TrackedPreferenceValidationDelegate::ValueState;

TrackedPreferenceHelper::TrackedPreferenceHelper(
    const std::string& pref_path,
    size_t reporting_id,
    size_t reporting_ids_count,
    prefs::mojom::TrackedPreferenceMetadata::EnforcementLevel enforcement_level,
    prefs::mojom::TrackedPreferenceMetadata::ValueType value_type)
    : pref_path_(pref_path),
      reporting_id_(reporting_id),
      reporting_ids_count_(reporting_ids_count),
      enforce_(enforcement_level == prefs::mojom::TrackedPreferenceMetadata::
                                        EnforcementLevel::ENFORCE_ON_LOAD),
      personal_(value_type ==
                prefs::mojom::TrackedPreferenceMetadata::ValueType::PERSONAL) {}

TrackedPreferenceHelper::ResetAction TrackedPreferenceHelper::GetAction(
    ValueState value_state) const {
  switch (value_state) {
    case ValueState::UNCHANGED:
    case ValueState::UNCHANGED_ENCRYPTED:
    case ValueState::UNCHANGED_VIA_HMAC_FALLBACK:
      // Desired case, nothing to do.
      return DONT_RESET;
    case ValueState::CLEARED:
    case ValueState::CLEARED_ENCRYPTED:
    case ValueState::CLEARED_VIA_HMAC_FALLBACK:
      // Unfortunate case, but there is nothing we can do.
      return DONT_RESET;
    case ValueState::TRUSTED_NULL_VALUE:  // Falls through.
    case ValueState::TRUSTED_UNKNOWN_VALUE:
      // It is okay to seed the hash in this case.
      return DONT_RESET;
    case ValueState::UNSUPPORTED:
      NOTREACHED()
          << "GetAction should not be called with an UNSUPPORTED value state";
    case ValueState::UNTRUSTED_UNKNOWN_VALUE:  // Falls through.
    case ValueState::CHANGED:
      return enforce_ ? DO_RESET : WANTED_RESET;
    case ValueState::CHANGED_ENCRYPTED:
      return enforce_ ? DO_RESET_ENCRYPTED : WANTED_RESET_ENCRYPTED;
    case ValueState::CHANGED_VIA_HMAC_FALLBACK:
      return enforce_ ? DO_RESET_LEGACY : WANTED_RESET_LEGACY;
  }
  NOTREACHED() << "Unexpected ValueState: " << value_state;
}

bool TrackedPreferenceHelper::IsPersonal() const {
  return personal_;
}

size_t TrackedPreferenceHelper::GetReportingId() const {
  return reporting_id_;
}
