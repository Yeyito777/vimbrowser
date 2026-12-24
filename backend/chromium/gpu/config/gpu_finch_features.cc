// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "gpu/config/gpu_finch_features.h"

#include "base/command_line.h"
#include "build/build_config.h"
#include "gpu/config/gpu_switches.h"

namespace features {

bool IsShaderDiskCacheEnabled(const base::CommandLine* command_line) {
  if (command_line->HasSwitch(switches::kDisableGpuShaderDiskCache)) {
    return false;
  }

  return true;
}

// This function should be called only from the browser process on all
// platforms. The Graphite enabled state is propagated via GpuPreferences to GPU
// process launch and then later to renderer processes via GpuFeatureInfo.
bool IsSkiaGraphiteEnabled(const base::CommandLine* command_line) {
  // Force disabling graphite if --disable-skia-graphite flag is specified.
  if (command_line->HasSwitch(switches::kDisableSkiaGraphite)) {
    return false;
  }

  // Force Graphite on if --enable-skia-graphite flag is specified.
  if (command_line->HasSwitch(switches::kEnableSkiaGraphite)) {
    return true;
  }

  // Every arm64 Mac has the Metal GPU family that Graphite needs.
  return BUILDFLAG(IS_MAC);
}

}  // namespace features
