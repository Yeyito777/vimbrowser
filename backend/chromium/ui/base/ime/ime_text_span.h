// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_BASE_IME_IME_TEXT_SPAN_H_
#define UI_BASE_IME_IME_TEXT_SPAN_H_

#include <stdint.h>

#include <vector>

#include "base/component_export.h"
#include "third_party/skia/include/core/SkColor.h"

namespace ui {

struct COMPONENT_EXPORT(UI_BASE_IME_TYPES) ImeTextSpan {
  enum class Thickness {
    kNone,
    kThin,
    kThick,
  };

  enum class UnderlineStyle {
    kNone,
    kSolid,
    kDot,
    kDash,
    kSquiggle,
  };

  explicit ImeTextSpan(
      size_t start_offset = 0,
      size_t end_offset = 0,
      Thickness thickness = Thickness::kThin,
      UnderlineStyle underline_style = UnderlineStyle::kSolid,
      SkColor background_color = SK_ColorTRANSPARENT,
      SkColor text_color = SK_ColorTRANSPARENT);

  ImeTextSpan(const ImeTextSpan& rhs);

  ~ImeTextSpan();

  friend bool operator==(const ImeTextSpan&, const ImeTextSpan&) = default;

  size_t start_offset;
  size_t end_offset;
  SkColor underline_color = SK_ColorTRANSPARENT;
  Thickness thickness;
  UnderlineStyle underline_style;
  SkColor text_color;
  SkColor background_color;
};

using ImeTextSpans = std::vector<ImeTextSpan>;

}  // namespace ui

#endif  // UI_BASE_IME_IME_TEXT_SPAN_H_
