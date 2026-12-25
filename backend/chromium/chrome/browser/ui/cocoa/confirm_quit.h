// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_COCOA_CONFIRM_QUIT_H_
#define CHROME_BROWSER_UI_COCOA_CONFIRM_QUIT_H_

#include "base/time/time.h"

class PrefRegistrySimple;

namespace confirm_quit {

// Registers the preference in app-wide local state.
void RegisterLocalState(PrefRegistrySimple* registry);

}  // namespace confirm_quit

#endif  // CHROME_BROWSER_UI_COCOA_CONFIRM_QUIT_H_
