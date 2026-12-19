// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VARIATIONS_VARIATIONS_SWITCHES_H_
#define COMPONENTS_VARIATIONS_VARIATIONS_SWITCHES_H_

#include "base/component_export.h"

namespace variations {
namespace switches {

// Alphabetical list of switches specific to the variations component. Document
// each in the .cc file.

COMPONENT_EXPORT(VARIATIONS)
extern const char kEnableBenchmarkingApi[];
COMPONENT_EXPORT(VARIATIONS)
extern const char kForceFieldTrialParams[];
COMPONENT_EXPORT(VARIATIONS)
extern const char kVariationsOverrideCountry[];
COMPONENT_EXPORT(VARIATIONS)
extern const char kVariationsStateFile[];

}  // namespace switches
}  // namespace variations

#endif  // COMPONENTS_VARIATIONS_VARIATIONS_SWITCHES_H_
