// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_BASE_FEATURES_H_
#define CC_BASE_FEATURES_H_

#include <string>

#include "base/feature_list.h"
#include "base/metrics/field_trial_params.h"
#include "build/build_config.h"
#include "cc/base/base_export.h"

namespace features {

// Use DMSAA instead of MSAA for rastering tiles.
constexpr static int kDefaultInterestAreaSizeInPixels = 3000;

CC_BASE_EXPORT bool IsEligibleForThrottleMainFrameTo60Hz();
CC_BASE_EXPORT void SetIsEligibleForThrottleMainFrameTo60Hz(bool is_eligible);

// When enabled, slim will receive CompositorFrameSink messages directly without
// the intermediate IO-thread hop.
}  // namespace features

#endif  // CC_BASE_FEATURES_H_
