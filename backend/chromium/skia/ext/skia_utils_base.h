// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SKIA_EXT_SKIA_UTILS_BASE_H_
#define SKIA_EXT_SKIA_UTILS_BASE_H_

#include <string>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkFlattenable.h"

class SkBitmap;
class SkFlattenable;
class SkData;
struct skcms_TransferFunction;

namespace skia {
// Converts an SkBitmap to an Opaque or Premul N32 SkBitmap with stride matching
// the width of each row. If the input is has the right format (N32 Opaque or
// Premul) without stride padding already, this assigns `in` to `out`, sharing
// the backing pixels. `out` may or may not be GPU-backed.
//
// If unsuccessful, returns false, but |out| may be modified.
//
// This should be called as early as possible at IPC endpoints from
// less-privileged contexts (e.g. on a message from the renderer process) if the
// code handling the SkBitmap wants to work with an N32 type, rather than
// delaying this conversion until a later time.
SK_API bool SkBitmapToN32OpaqueOrPremul(const SkBitmap& in, SkBitmap* out);
SK_API std::string SkcmsTransferFunctionToString(
    const skcms_TransferFunction& f);

// Helper for converting a `SkData` into a `base::span<const uint8_t>` (the
// generic `base::as_byte_span` won't accept an `SkData` as input because it
// returns `void*` from `SkData::data` accessor).
SK_API base::span<const uint8_t> as_byte_span(
    const SkData& sk_data LIFETIME_BOUND);

// Helper for getting a writable (byte) span from a `SkData`. Requires that the
// SkData only has a single reference.
SK_API base::span<uint8_t> as_writable_byte_span(SkData& data LIFETIME_BOUND);

}  // namespace skia

#endif  // SKIA_EXT_SKIA_UTILS_BASE_H_
