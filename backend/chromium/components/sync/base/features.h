// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SYNC_BASE_FEATURES_H_
#define COMPONENTS_SYNC_BASE_FEATURES_H_

#include "base/feature_list.h"
#include "base/metrics/field_trial_params.h"

namespace syncer {

// Feature flag to replace all sync-related UI with sign-in ones.
BASE_DECLARE_FEATURE(kReplaceSyncPromosWithSignInPromos);

// Enables syncing extensions only if the user newly signs in to Chrome, not if
// they were already signed in by the time `kReplaceSyncPromosWithSignInPromos`
// was enabled.
BASE_DECLARE_FEATURE_PARAM(bool, kExplicitSigninForExtensions);

// Enables syncing bookmarks and reading list only if the user newly signs in to
// Chrome, not if they were already signed in by the time
// `kReplaceSyncPromosWithSignInPromos` was enabled.
BASE_DECLARE_FEATURE_PARAM(bool, kExplicitSigninForBookmarks);

// If enabled, allowlisted priority preferences will be synced even if the
// preferences user toggle is off. Note that this flag is only meaningful if
// kEnablePreferencesAccountStorage is enabled.
BASE_DECLARE_FEATURE(kSyncSupportAlwaysSyncingPriorityPreferences);

// If enabled, the preferences sync service will use the selected types to
// determine whether the pref values should be set in the account storage.
BASE_DECLARE_FEATURE(kSyncPreferencesUseSelectedTypes);

}  // namespace syncer

#endif  // COMPONENTS_SYNC_BASE_FEATURES_H_
