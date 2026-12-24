// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/base/ime/ime_text_span.h"

namespace ui {

ImeTextSpan::ImeTextSpan(size_t start_offset,
                         size_t end_offset,
                         Thickness thickness,
                         UnderlineStyle underline_style,
                         SkColor background_color,
                         SkColor text_color)
    : start_offset(start_offset),
      end_offset(end_offset),
      thickness(thickness),
      underline_style(underline_style),
      text_color(text_color),
      background_color(background_color) {}

ImeTextSpan::ImeTextSpan(const ImeTextSpan& rhs) = default;

ImeTextSpan::~ImeTextSpan() = default;

}  // namespace ui
