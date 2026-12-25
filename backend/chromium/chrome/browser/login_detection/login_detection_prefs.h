// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_LOGIN_DETECTION_LOGIN_DETECTION_PREFS_H_
#define CHROME_BROWSER_LOGIN_DETECTION_LOGIN_DETECTION_PREFS_H_

#include "url/gurl.h"
#include "url/origin.h"

class PrefRegistrySimple;
class PrefService;

namespace login_detection {

namespace prefs {

// Registers the prefs used by login detection.
void RegisterProfilePrefs(PrefRegistrySimple* registry);

// Clears the prefs.
void RemoveLoginDetectionData(PrefService* prefs);

}  // namespace prefs

}  // namespace login_detection

#endif  // CHROME_BROWSER_LOGIN_DETECTION_LOGIN_DETECTION_PREFS_H_
