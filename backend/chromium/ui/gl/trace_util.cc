// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gl/trace_util.h"

#include "base/format_macros.h"
#include "base/strings/stringprintf.h"

namespace gl {

base::trace_event::MemoryAllocatorDumpGuid GetGLTextureRasterGUIDForTracing(
    uint32_t texture_id) {
  return base::trace_event::MemoryAllocatorDumpGuid(
      base::StringPrintf("gl-texture-raster-gpu-process/%d", texture_id));
}

}  // namespace gl
