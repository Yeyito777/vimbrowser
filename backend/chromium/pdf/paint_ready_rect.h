// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef PDF_PAINT_READY_RECT_H_
#define PDF_PAINT_READY_RECT_H_

#include <optional>

#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/rect.h"

namespace chrome_pdf {

// An area whose pixels are ready to copy from the client's bitmap. If `fill` is
// set, paint that color instead, without waiting for the rest of the viewport.
struct PaintReadyRect {
  gfx::Rect rect;
  std::optional<SkColor> fill;
};

}  // namespace chrome_pdf

#endif  // PDF_PAINT_READY_RECT_H_
