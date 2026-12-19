// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_OMNIBOX_BROWSER_OMNIBOX_PREFS_H_
#define COMPONENTS_OMNIBOX_BROWSER_OMNIBOX_PREFS_H_

#include "components/omnibox/browser/omnibox_pref_names.h"

class PrefRegistrySimple;

namespace omnibox {

void RegisterProfilePrefs(PrefRegistrySimple* registry);

// Registers the omnibox prefs that are stored in Local State. These prefs are
// not tied to a specific profile.
void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

}  // namespace omnibox

#endif  // COMPONENTS_OMNIBOX_BROWSER_OMNIBOX_PREFS_H_
