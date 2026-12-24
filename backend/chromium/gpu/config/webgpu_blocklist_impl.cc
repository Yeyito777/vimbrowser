// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "gpu/config/webgpu_blocklist_impl.h"

#include "third_party/dawn/include/dawn/webgpu_cpp.h"
#include "ui/gl/buildflags.h"

namespace gpu {

WebGPUBlocklistResultImpl IsWebGPUAdapterBlocklisted(
    const wgpu::Adapter& adapter) {
#if BUILDFLAG(USE_DAWN)
  wgpu::AdapterInfo info;
  adapter.GetInfo(&info);
  if (info.adapterType == wgpu::AdapterType::CPU) {
    return {.blocked = true,
            .reason =
                "crbug.com/40057808: CPU adapters not fully tested or "
                "conformant."};
  }
  return {.blocked = false, .reason = ""};
#else
  return {.blocked = true, .reason = "BUILDFLAG(USE_DAWN) is false."};
#endif
}

}  // namespace gpu
