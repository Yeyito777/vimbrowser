// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/color/color_metrics.h"

#include "base/command_line.h"
#include "base/metrics/histogram_functions.h"

namespace {
// Used to determine if we are running in the browser process for metrics
// purposes.
bool IsBrowserProcess() {
  // Browser process does not specify a type.
  return base::CommandLine::ForCurrentProcess()
      ->GetSwitchValueASCII("type")
      .empty();
}

}  // namespace

namespace ui {
}  // namespace ui
