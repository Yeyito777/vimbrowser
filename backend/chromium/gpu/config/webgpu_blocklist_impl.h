// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef GPU_CONFIG_WEBGPU_BLOCKLIST_IMPL_H_
#define GPU_CONFIG_WEBGPU_BLOCKLIST_IMPL_H_

#include <cstdint>
#include <string>

#include "gpu/config/gpu_config_export.h"

namespace wgpu {
class Adapter;
struct AdapterInfo;
}

namespace gpu {

struct WebGPUBlocklistResultImpl {
  bool blocked;
  std::string reason;
};

GPU_CONFIG_EXPORT WebGPUBlocklistResultImpl
IsWebGPUAdapterBlocklisted(const wgpu::Adapter& adapter);

}  // namespace gpu

#endif  // GPU_CONFIG_WEBGPU_BLOCKLIST_IMPL_H_
