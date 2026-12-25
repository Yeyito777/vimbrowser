// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gfx/skia_color_space_util.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"

namespace gfx {

skcms_TransferFunction SkTransferFnInverse(const skcms_TransferFunction& fn) {
  skcms_TransferFunction fn_inv = {0};
  if (fn.a > 0 && fn.g > 0) {
    double a_to_the_g = std::pow(fn.a, fn.g);
    fn_inv.a = 1.f / a_to_the_g;
    fn_inv.b = -fn.e / a_to_the_g;
    fn_inv.g = 1.f / fn.g;
  }
  fn_inv.d = fn.c * fn.d + fn.f;
  fn_inv.e = -fn.b / fn.a;
  if (fn.c != 0) {
    fn_inv.c = 1.f / fn.c;
    fn_inv.f = -fn.f / fn.c;
  }
  return fn_inv;
}

SkM44 COLOR_SPACE_EXPORT SkM44FromSkcmsMatrix3x3(const skcms_Matrix3x3& in) {
  constexpr size_t kNumElements = 9u;
  static_assert(sizeof(in.vals) == sizeof(float) * kNumElements);
  // SAFETY: skcms_Matrix3x3 is a 3x3 matrix, and we've verified it has 9
  // elements as expected.
  return SkM44FromRowMajor3x3(UNSAFE_BUFFERS(
      base::span<const float, kNumElements>(&in.vals[0][0], kNumElements)));
}

SkM44 SkM44FromRowMajor3x3(base::span<const float, 9u> scale_3x3) {
  // clang-format off
  return SkM44(
      scale_3x3[0], scale_3x3[1], scale_3x3[2], 0,
      scale_3x3[3], scale_3x3[4], scale_3x3[5], 0,
      scale_3x3[6], scale_3x3[7], scale_3x3[8], 0,
      0, 0, 0, 1);
  // clang-format on
}

}  // namespace gfx
