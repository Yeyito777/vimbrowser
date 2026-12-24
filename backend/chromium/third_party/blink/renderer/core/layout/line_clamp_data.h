// Copyright 2024 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_LAYOUT_LINE_CLAMP_DATA_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_LAYOUT_LINE_CLAMP_DATA_H_

#include <optional>

#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"

namespace blink {

struct LineClampData {
  DISALLOW_NEW();

  // If we're clamping by lines, returns the number of lines until clamp.
  std::optional<int> LinesUntilClamp() const {
    if (clamps_by_lines) {
      return lines_until_clamp;
    }
    return std::nullopt;
  }

  bool IsAtClampPoint() const {
    return clamps_by_lines && lines_until_clamp == 1;
  }

  bool IsPastClampPoint() const {
    return clamps_by_lines && lines_until_clamp <= 0;
  }

  bool operator==(const LineClampData& other) const {
    return clamps_by_lines == other.clamps_by_lines &&
           (!clamps_by_lines || lines_until_clamp == other.lines_until_clamp);
  }

  // When `clamps_by_lines`, the number of lines until the clamp point. A value
  // of 1 indicates the current line should be clamped. May go negative.
  int lines_until_clamp = 0;

  // Whether to clamp after a given number of lines.
  bool clamps_by_lines = false;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_LAYOUT_LINE_CLAMP_DATA_H_
