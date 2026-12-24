// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/views/cascading_property.h"

#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/color_utils.h"
#include "ui/views/view.h"

namespace views {

SkColor GetCascadingBackgroundColor(View* view) {
  return view->GetColorProvider()->GetColor(ui::kColorWindowBackground);
}

SkColor GetCascadingAccentColor(View* view) {
  const SkColor default_color =
      view->GetColorProvider()->GetColor(ui::kColorFocusableBorderFocused);
  const SkColor background_color = GetCascadingBackgroundColor(view);
  return color_utils::BlendForMinContrast(
             default_color, background_color, std::nullopt,
             color_utils::kMinimumVisibleContrastRatio)
      .color;
}

}  // namespace views
