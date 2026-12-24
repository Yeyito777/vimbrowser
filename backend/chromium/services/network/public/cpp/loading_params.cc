// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/network/public/cpp/loading_params.h"

#include <algorithm>

#include "base/numerics/clamped_math.h"
#include "base/system/sys_info.h"
#include "build/build_config.h"
#include "net/base/mime_sniffer.h"

namespace network {

namespace {

// The default Mojo ring buffer size, used to send the content body.
constexpr uint32_t kDefaultDataPipeAllocationSize = 512 * 1024;

// The larger ring buffer size, used primarily for network::URLLoader loads.
// This value was optimized via Finch: see crbug.com/1041006.
constexpr uint32_t kLargerDataPipeAllocationSize = 2 * 1024 * 1024;

// The smallest buffer size must be larger than the maximum MIME sniffing
// chunk size. This is assumed several places in content/browser/loader.
static_assert(kDefaultDataPipeAllocationSize < kLargerDataPipeAllocationSize);
static_assert(kDefaultDataPipeAllocationSize >= net::kMaxBytesToSniff,
              "Smallest data pipe size must be at least as large as a "
              "MIME-type sniffing buffer.");

// The writer finds the end of the body by asking for more, for which it needs
// free space in the pipe. With room to spare it never waits for the reader to
// take a body that fits. This is also enough for MIME sniffing.
constexpr uint32_t kSpareDataPipeSize = 4096;
static_assert(kSpareDataPipeSize > net::kMaxBytesToSniff);

// A page may leave bodies unread, and one that doesn't fit its pipe then keeps
// its connection. So be generous to compressed bodies, whose decoded size isn't
// known: real ones shrink by far less than this.
constexpr int64_t kMaxExpectedCompressionRatio = 64;
constexpr int64_t kMinDecodedDataPipeSize = 256 * 1024;

}  // namespace

uint32_t GetDataPipeDefaultAllocationSize(DataPipeAllocationSize option) {
#if BUILDFLAG(IS_CHROMEOS) || defined(ARCH_CPU_32_BITS)
  // TODO(crbug.com/1306998): ChromeOS experiences a much higher OOM crash
  // rate if the larger data pipe size is used.
  //
  // On 32 bit architectures, address space and address space fragmentation are
  // both concerns. There, don't attempt to have a 2MiB buffer. See
  // crbug/385632154 for an example where this was causing crashes.
  return kDefaultDataPipeAllocationSize;
#else
  switch (option) {
    case DataPipeAllocationSize::kDefaultSizeOnly:
      return kDefaultDataPipeAllocationSize;
    case DataPipeAllocationSize::kLargerSizeIfPossible:
      return kLargerDataPipeAllocationSize;
  }
#endif
}

uint32_t GetDataPipeSizeForBody(int64_t content_length,
                                int64_t encoded_length) {
  const int64_t max_size = GetDataPipeDefaultAllocationSize(
      DataPipeAllocationSize::kLargerSizeIfPossible);
  int64_t size = max_size;
  if (content_length >= 0) {
    size = base::ClampAdd(content_length, kSpareDataPipeSize);
  } else if (encoded_length >= 0) {
    size = std::max<int64_t>(
        base::ClampMul(encoded_length, kMaxExpectedCompressionRatio),
        kMinDecodedDataPipeSize);
  }
  return static_cast<uint32_t>(std::min(size, max_size));
}

}  // namespace network
