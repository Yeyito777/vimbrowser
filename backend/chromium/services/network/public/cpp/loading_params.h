// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_NETWORK_PUBLIC_CPP_LOADING_PARAMS_H_
#define SERVICES_NETWORK_PUBLIC_CPP_LOADING_PARAMS_H_

#include <stdint.h>

#include <cstdlib>

#include "base/component_export.h"

namespace network {

// The maximal number of bytes consumed in a loading task. When there are more
// bytes in the data pipe, they will be consumed in following tasks. Setting too
// small of a number will generate many tasks but setting a too large of a
// number will lead to thread janks. This value was optimized via Finch:
// see crbug.com/1041006.
inline constexpr size_t kMaxNumConsumedBytesInTask = 1024 * 1024;

enum class DataPipeAllocationSize {
  kDefaultSizeOnly,
  kLargerSizeIfPossible,
};

COMPONENT_EXPORT(NETWORK_CPP)
extern uint32_t GetDataPipeDefaultAllocationSize(
    DataPipeAllocationSize = DataPipeAllocationSize::kDefaultSizeOnly);

// Returns the size of the pipe for a response body. All of a pipe's memory is
// allocated and zeroed when it is created, so a small response shouldn't get
// the largest one. `content_length` is the size of the decoded body, or -1 if
// it isn't known; `encoded_length` is the size of a compressed body, or -1.
COMPONENT_EXPORT(NETWORK_CPP)
extern uint32_t GetDataPipeSizeForBody(int64_t content_length,
                                       int64_t encoded_length);

}  // namespace network

#endif  // SERVICES_NETWORK_PUBLIC_CPP_LOADING_PARAMS_H_
