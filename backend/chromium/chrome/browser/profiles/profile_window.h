// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PROFILES_PROFILE_WINDOW_H_
#define CHROME_BROWSER_PROFILES_PROFILE_WINDOW_H_

#include "base/functional/callback.h"

class Browser;
class Profile;

namespace base {
class FilePath;
}

namespace profiles {

// Activate only an existing window in the requested profile. Profile loading
// and window creation belong to the shell. On failure the callback gets null.
void SwitchToProfile(const base::FilePath& path,
                     bool always_create,
                     base::OnceCallback<void(Browser*)> callback = {});

// Close all the browser windows for |profile|.
void CloseProfileWindows(Profile* profile);

}  // namespace profiles

#endif  // CHROME_BROWSER_PROFILES_PROFILE_WINDOW_H_
