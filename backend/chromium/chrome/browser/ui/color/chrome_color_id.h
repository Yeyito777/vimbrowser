// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_COLOR_CHROME_COLOR_ID_H_
#define CHROME_BROWSER_UI_COLOR_CHROME_COLOR_ID_H_

#include "components/color/color_id.h"
#include "ui/color/color_id.h"

// Only the colors that something in this browser reads, and the colors these
// are made from. Chrome's toolbar, tab strip, omnibox, side panel and new tab
// page are gone.

// clang-format off
#define CHROME_COLOR_IDS \
  /* Avatar colors. */ \
  E_CPONLY(kColorAvatarStroke, kChromeColorsStart, kChromeColorsStart) \
  E_CPONLY(kColorAvatarFillForContrast) \
  /* Desktop media picker colors. */ \
  E_CPONLY(kColorDesktopMediaPickerDescriptionLabel) \
  /* Hover button colors. */ \
  E_CPONLY(kColorHoverButtonBackgroundHovered) \
  /* Picture-in-Picture window colors. */ \
  E_CPONLY(kColorPipWindowBackground) \
  E_CPONLY(kColorPipWindowForeground) \
  E_CPONLY(kColorPipWindowForegroundInactive) \
  E_CPONLY(kColorPipWindowScrimFull) \
  E_CPONLY(kColorPipWindowScrimTopGradientStart) \
  E_CPONLY(kColorPipWindowScrimTopGradientEnd) \
  E_CPONLY(kColorPipWindowScrimBottomGradientStart) \
  E_CPONLY(kColorPipWindowScrimBottomGradientEnd) \
  /* Toolbar colors. */ \
  E_CPONLY(kColorToolbar) \
  E_CPONLY(kColorToolbarButtonIcon) \
  E_CPONLY(kColorToolbarButtonIconDefault) \
  E_CPONLY(kColorToolbarText) \
  E_CPONLY(kColorToolbarTextDefault) \

#include "ui/color/color_id_macros.inc"

enum ChromeColorIds : ui::ColorId {
  kChromeColorsStart = color::kComponentsColorsEnd,

  CHROME_COLOR_IDS

  kChromeColorsEnd,
};

// Note that this second include is not redundant. The second inclusion of the
// .inc file serves to undefine the macros the first inclusion defined.
#include "ui/color/color_id_macros.inc"

// clang-format on

#endif  // CHROME_BROWSER_UI_COLOR_CHROME_COLOR_ID_H_
