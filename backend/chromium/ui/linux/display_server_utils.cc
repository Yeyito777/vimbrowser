// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/linux/display_server_utils.h"

#include <optional>
#include <string>

#include "base/command_line.h"
#include "base/environment.h"
#include "base/logging.h"
#include "ui/base/ozone_buildflags.h"
#include "ui/ozone/public/ozone_switches.h"

namespace ui {

namespace {}  // namespace

void SetOzonePlatformForLinuxIfNeeded(base::CommandLine& command_line) {
  // On the desktop, we fix the platform name if necessary.
  // See https://crbug.com/1246928.
  if (command_line.HasSwitch(switches::kOzonePlatform)) {
    return;
  }

#if BUILDFLAG(SUPPORTS_OZONE_X11)
  command_line.AppendSwitchASCII(switches::kOzonePlatform, "x11");
#endif
}

bool HasWaylandDisplay(base::Environment& env) {
  return false;
}

bool HasX11Display(base::Environment& env) {
#if !BUILDFLAG(SUPPORTS_OZONE_X11)
  return false;
#else
  return env.GetVar("DISPLAY").has_value();
#endif  // !BUILDFLAG(SUPPORTS_OZONE_X11)
}

}  // namespace ui
