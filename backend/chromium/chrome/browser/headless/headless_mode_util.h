// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_HEADLESS_HEADLESS_MODE_UTIL_H_
#define CHROME_BROWSER_HEADLESS_HEADLESS_MODE_UTIL_H_

#include <memory>

#include "base/command_line.h"
#include "base/types/expected.h"

namespace headless {

// Returns positive if Chrome headless mode is in effect. In this mode Chrome is
// running without any visible UI.
bool IsHeadlessMode();

}  // namespace headless

#endif  // CHROME_BROWSER_HEADLESS_HEADLESS_MODE_UTIL_H_
