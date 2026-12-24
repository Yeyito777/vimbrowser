// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/sync/base/features.h"

#include "base/feature_list.h"
#include "build/build_config.h"

namespace syncer {

BASE_FEATURE(kSyncSupportAlwaysSyncingPriorityPreferences,
             base::FEATURE_ENABLED_BY_DEFAULT);

BASE_FEATURE(kSyncPreferencesUseSelectedTypes,
             base::FEATURE_ENABLED_BY_DEFAULT);

}  // namespace syncer
