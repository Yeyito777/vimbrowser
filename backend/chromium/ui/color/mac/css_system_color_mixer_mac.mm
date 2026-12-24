// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/skia/include/core/SkColor.h"
#include "ui/color/color_id.h"
#include "ui/color/color_mixer.h"
#include "ui/color/color_provider_utils.h"
#include "ui/color/color_recipe.h"

namespace ui {

// Maps the native Mac system colors to their corresponding CSS system
// colors.
void MapNativeColorsToCssSystemColors(ColorMixer& mixer, ColorProviderKey key) {
  // The default blue color for the system highlight color, which can be
  // obtained through
  // `skia::NSSystemColorToSkColor(NSColor.selectedTextBackgroundColor)`.
  // This results in #b3d7ff.
  mixer[kColorCssSystemHighlight] = {SkColorSetRGB(0xb3, 0xd7, 0xff)};
  mixer[kColorCssSystemHighlightText] = {SK_ColorBLACK};
}

}  // namespace ui
