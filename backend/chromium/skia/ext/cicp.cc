// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "skia/ext/cicp.h"

namespace skia {

sk_sp<SkColorSpace> CICPGetSkColorSpace(uint8_t color_primaries,
                                        uint8_t transfer_characteristics,
                                        uint8_t matrix_coefficients,
                                        uint8_t full_range_flag,
                                        bool prefer_srgb_trfn) {
  if (matrix_coefficients != 0) {
    return nullptr;
  }

  // TODO(https://crbug.com/40229816): Implement this if needed.
  if (full_range_flag != 1) {
    return nullptr;
  }

  auto transfer_id =
      static_cast<SkNamedTransferFn::CicpId>(transfer_characteristics);
  if (prefer_srgb_trfn) {
    switch (transfer_id) {
      case SkNamedTransferFn::CicpId::kRec709:
      case SkNamedTransferFn::CicpId::kRec601:
      case SkNamedTransferFn::CicpId::kIEC61966_2_4:
        transfer_id = SkNamedTransferFn::CicpId::kSRGB;
        break;
      default:
        break;
    };
  }

  auto primaries_id = static_cast<SkNamedPrimaries::CicpId>(color_primaries);
  return SkColorSpace::MakeCICP(primaries_id, transfer_id);
}

}  // namespace skia
