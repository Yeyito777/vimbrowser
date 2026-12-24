// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/paint/fragment_painter.h"

#include "third_party/blink/renderer/core/layout/outline_utils.h"
#include "third_party/blink/renderer/core/paint/outline_painter.h"
#include "third_party/blink/renderer/core/paint/paint_info.h"
#include "third_party/blink/renderer/core/style/computed_style.h"
#include "third_party/blink/renderer/platform/graphics/graphics_context_state_saver.h"
#include "third_party/blink/renderer/platform/graphics/paint/drawing_recorder.h"

namespace blink {

void FragmentPainter::PaintOutline(const PaintInfo& paint_info,
                                   const PhysicalOffset& paint_offset,
                                   const ComputedStyle& style_to_use) {
  const PhysicalBoxFragment& fragment = PhysicalFragment();
  DCHECK(HasPaintedOutline(style_to_use, fragment.GetNode()));
  VectorOutlineRectCollector collector;
  LayoutObject::OutlineInfo info;
  fragment.AddSelfOutlineRects(
      paint_offset, style_to_use.OutlineRectsShouldIncludeBlockInkOverflow(),
      collector, &info);

  VectorOf<PhysicalRect> outline_rects = collector.TakeRects();
  if (outline_rects.empty())
    return;

  OutlinePainter::PaintOutlineRects(paint_info, GetDisplayItemClient(),
                                    outline_rects, info, style_to_use,
                                    fragment.GetLayoutObject());
}

}  // namespace blink
