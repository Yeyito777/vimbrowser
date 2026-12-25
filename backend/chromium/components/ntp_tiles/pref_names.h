// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_NTP_TILES_PREF_NAMES_H_
#define COMPONENTS_NTP_TILES_PREF_NAMES_H_

#include "build/branding_buildflags.h"
#include "build/build_config.h"

namespace ntp_tiles::prefs {

// Prefs used to cache custom links.

// Prefs used to cache enterprise shortcuts.
inline constexpr char kEnterpriseShortcutsPolicyList[] =
    "enterprise_shortcuts.policy_list";
inline constexpr char kEnterpriseShortcutsUserList[] =
    "enterprise_shortcuts.user_list";

}  // namespace ntp_tiles::prefs

#endif  // COMPONENTS_NTP_TILES_PREF_NAMES_H_
