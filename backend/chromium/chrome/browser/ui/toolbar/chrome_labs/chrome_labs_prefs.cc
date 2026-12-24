// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/toolbar/chrome_labs/chrome_labs_prefs.h"

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_registry_simple.h"

namespace chrome_labs_prefs {

// Boolean pref indicating whether Chrome Labs experimental features are enabled
// with toolbar entry point. This pref is mapped to an enterprise policy value
// that can be used to forcibly turn off Chrome Labs. Other conditions will
// still need to be met for the feature to be shown.
const char kBrowserLabsEnabledEnterprisePolicy[] = "browser_labs_enabled";


// Default value if kChromeLabsActivationThreshold preference has not been
// set.
const int kChromeLabsActivationThresholdDefaultValue = -1;

// Sentinel time value for |kChromeLabsNewBadgeDict| pref to indicate the
// experiment is new but not seen by the user yet. Non-sentinel time values
// are guaranteed to be non-negative.
const int kChromeLabsNewExperimentPrefValue = -1;

}  // namespace chrome_labs_prefs
