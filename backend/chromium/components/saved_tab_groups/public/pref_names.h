// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SAVED_TAB_GROUPS_PUBLIC_PREF_NAMES_H_
#define COMPONENTS_SAVED_TAB_GROUPS_PUBLIC_PREF_NAMES_H_

#include <vector>

namespace signin {
class GaiaIdHash;
}

namespace user_prefs {
class PrefRegistrySyncable;
}

class PrefService;

namespace tab_groups::prefs {

// Retain the existing preference names for account-store merging and
// cleanup when an account is removed. There is no tab group sync service.
inline constexpr char kSyncableTabGroups[] = "tabgroup.sync_enabled";
inline constexpr char kAutoPinNewTabGroups[] = "auto_pin_new_tab_groups";
inline constexpr char kLocallyClosedRemoteTabGroupIds[] =
    "saved_tab_groups.closed_remote_group_ids";

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

// Drops all account-keyed pref entries for accounts that are *not* listed in
// `available_gaia_ids`.
void KeepAccountSettingsPrefsOnlyForUsers(
    PrefService* pref_service,
    const std::vector<signin::GaiaIdHash>& available_gaia_ids);

}  // namespace tab_groups::prefs

#endif  // COMPONENTS_SAVED_TAB_GROUPS_PUBLIC_PREF_NAMES_H_
