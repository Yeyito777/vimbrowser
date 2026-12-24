// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_OMNIBOX_COMMON_OMNIBOX_FEATURES_H_
#define COMPONENTS_OMNIBOX_COMMON_OMNIBOX_FEATURES_H_

#include "base/feature_list.h"
#include "base/metrics/field_trial_params.h"

namespace omnibox {

// Features below this line should be sorted alphabetically by their comments.

// Document provider and domain suggestions
BASE_DECLARE_FEATURE(kDocumentProvider);

// Omnibox UI - these affect the UI or function of the location bar (not the
// popup).
BASE_DECLARE_FEATURE(kAiModeOmniboxEntryPoint);

extern const char kDefaultTypedNavigationsToHttpsTimeoutParam[];

// Enable debug logs that can be read from an internals page.
BASE_DECLARE_FEATURE(kOmniboxDebugLogs);

}  // namespace omnibox

#endif  // COMPONENTS_OMNIBOX_COMMON_OMNIBOX_FEATURES_H_
