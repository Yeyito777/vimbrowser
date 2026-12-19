// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_STARTUP_SESSION_STARTUP_H_
#define CHROME_BROWSER_UI_STARTUP_SESSION_STARTUP_H_

#include "chrome/browser/prefs/session_startup_pref.h"

class Profile;
namespace base {
class CommandLine;
}

namespace startup {

// Profile storage and cookie lifetime still depend on session preferences,
// independently of Vimbrowser's own tab restoration.
SessionStartupPref GetSessionStartupPref(const base::CommandLine& command_line,
                                         const Profile* profile);

}  // namespace startup

#endif  // CHROME_BROWSER_UI_STARTUP_SESSION_STARTUP_H_
