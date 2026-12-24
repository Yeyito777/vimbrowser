// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/enterprise/signin/enterprise_signin_prefs.h"

#include "components/prefs/pref_registry_simple.h"

namespace enterprise_signin {

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterStringPref(prefs::kPolicyRecoveryToken, std::string());
}

}  // namespace enterprise_signin
