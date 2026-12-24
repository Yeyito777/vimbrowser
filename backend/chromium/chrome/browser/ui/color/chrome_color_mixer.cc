// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/color/chrome_color_mixer.h"

#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/color/chrome_color_provider_utils.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/color/color_id.h"
#include "ui/color/color_mixer.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_recipe.h"
#include "ui/color/color_transform.h"
#include "ui/gfx/color_palette.h"

void AddChromeColorMixer(ui::ColorProvider* provider,
                         const ui::ColorProviderKey& key) {
  const bool dark_mode =
      key.color_mode == ui::ColorProviderKey::ColorMode::kDark;
  ui::ColorMixer& mixer = provider->AddMixer();

  mixer[kColorAvatarStroke] = {kColorToolbarButtonIcon};
  mixer[kColorAvatarFillForContrast] = {kColorToolbar};

  mixer[kColorHoverButtonBackgroundHovered] = {ui::kColorSysStateHoverOnSubtle};
  mixer[kColorPipWindowBackground] = {SK_ColorBLACK};
  mixer[kColorPipWindowForeground] =
      ui::GetColorWithMaxContrast(kColorPipWindowBackground);
  mixer[kColorPipWindowForegroundInactive] = {gfx::kGoogleGrey500};
  mixer[kColorPipWindowScrimFull] = {SkColorSetA(SK_ColorBLACK, 0x66)};
  mixer[kColorPipWindowScrimTopGradientStart] = {
      SkColorSetA(SK_ColorBLACK, 0xCD)};
  mixer[kColorPipWindowScrimTopGradientEnd] = {
      SkColorSetA(SK_ColorBLACK, 0x00)};
  mixer[kColorPipWindowScrimBottomGradientStart] = {
      SkColorSetA(SK_ColorBLACK, 0x00)};
  mixer[kColorPipWindowScrimBottomGradientEnd] = {
      SkColorSetA(SK_ColorBLACK, 0xCD)};

  mixer[kColorToolbar] = {dark_mode ? SkColorSetRGB(0x35, 0x36, 0x3A)
                                    : SK_ColorWHITE};
  mixer[kColorToolbarButtonIcon] = {kColorToolbarButtonIconDefault};
  if (dark_mode) {
    // kGoogleGrey700 -> kGoogleGrey100
    mixer[kColorToolbarButtonIconDefault] =
        ui::HSLShift(gfx::kGoogleGrey700, {-1, 0.57, 0.9605});
  } else {
    mixer[kColorToolbarButtonIconDefault] = {gfx::kGoogleGrey700};
  }
  mixer[kColorToolbarText] = {kColorToolbarTextDefault};
  mixer[kColorToolbarTextDefault] = {dark_mode ? SK_ColorWHITE
                                               : gfx::kGoogleGrey800};

  // Apply high contrast recipes if necessary.
  if (!ShouldApplyHighContrastColors(key)) {
    return;
  }
  mixer[kColorToolbar] = {dark_mode ? SK_ColorBLACK : SK_ColorWHITE};
  mixer[kColorToolbarText] = {dark_mode ? SK_ColorWHITE : SK_ColorBLACK};
  mixer[ui::kColorFrameActive] = {SK_ColorDKGRAY};
  mixer[ui::kColorFrameInactive] = {SK_ColorGRAY};
}
