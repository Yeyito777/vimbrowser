// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/saved_tab_groups/public/pref_names.h"

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace tab_groups::prefs {

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  // Disables cross-device syncing for older clients. For newer clients,
  // this value is never read.
  registry->RegisterBooleanPref(prefs::kSyncableTabGroups, false);

  registry->RegisterDictionaryPref(prefs::kLocallyClosedRemoteTabGroupIds,
                                   base::DictValue());
}

}  // namespace tab_groups::prefs
