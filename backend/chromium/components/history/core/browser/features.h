// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_HISTORY_CORE_BROWSER_FEATURES_H_
#define COMPONENTS_HISTORY_CORE_BROWSER_FEATURES_H_

#include "base/component_export.h"
#include "base/feature_list.h"

namespace history {

// When enabled, this feature flag begins populating the VisitedLinkDatabase
// with data.
COMPONENT_EXPORT(HISTORY_FEATURES)
BASE_DECLARE_FEATURE(kPopulateVisitedLinkDatabase);

COMPONENT_EXPORT(HISTORY_FEATURES) BASE_DECLARE_FEATURE(kVisitedLinksOn404);

COMPONENT_EXPORT(HISTORY_FEATURES)
BASE_DECLARE_FEATURE(kRazeOldHistoryDatabase);

}  // namespace history

#endif  // COMPONENTS_HISTORY_CORE_BROWSER_FEATURES_H_
