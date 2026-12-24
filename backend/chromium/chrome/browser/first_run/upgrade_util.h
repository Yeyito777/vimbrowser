// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_FIRST_RUN_UPGRADE_UTIL_H_
#define CHROME_BROWSER_FIRST_RUN_UPGRADE_UTIL_H_

#include <memory>

#include "base/functional/callback_forward.h"
#include "build/build_config.h"

static_assert(!BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_CHROMEOS),
              "Not used on Android or ChromeOS");

namespace base {
class CommandLine;
}

namespace upgrade_util {

// Launches Chrome again simulating a "user" launch. If Chrome could not be
// launched, returns false.
bool RelaunchChromeBrowser(const base::CommandLine& command_line);


using RelaunchChromeBrowserCallback =
    base::RepeatingCallback<bool(const base::CommandLine&)>;

}  // namespace upgrade_util

#endif  // CHROME_BROWSER_FIRST_RUN_UPGRADE_UTIL_H_
