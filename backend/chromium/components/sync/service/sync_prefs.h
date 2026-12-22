// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SYNC_SERVICE_SYNC_PREFS_H_
#define COMPONENTS_SYNC_SERVICE_SYNC_PREFS_H_

#include "components/sync/base/user_selectable_type.h"

class PrefRegistrySimple;
class PrefValueMap;

namespace syncer {

// Policy handlers share the same mapping between selectable types and managed
// preference keys. Existing per-account data in Preferences stays untouched.
void RegisterSyncPolicyPrefs(PrefRegistrySimple* registry);
void DisableSyncTypeByPolicy(PrefValueMap* policy_prefs, UserSelectableType type);

}  // namespace syncer

#endif  // COMPONENTS_SYNC_SERVICE_SYNC_PREFS_H_
