// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_COMMON_PREF_FONT_FAMILY_NAMES_H_
#define CHROME_COMMON_PREF_FONT_FAMILY_NAMES_H_

#include <algorithm>
#include <array>
#include <functional>
#include <string_view>

#include "chrome/common/pref_font_webkit_names.h"

namespace prefs {

// The registry and renderer preference cache use the same immutable names.
// Each family occupies one contiguous range, including scripts with no default.
#include "chrome/common/pref_font_script_names-inl.h"
#define EXPAND_SCRIPT_FONT(family, script) family "." script,
inline constexpr auto kFontFamilyPrefNames = std::to_array<std::string_view>({
    ALL_FONT_SCRIPTS(WEBKIT_WEBPREFS_FONTS_CURSIVE)
    ALL_FONT_SCRIPTS(WEBKIT_WEBPREFS_FONTS_FANTASY)
    ALL_FONT_SCRIPTS(WEBKIT_WEBPREFS_FONTS_FIXED)
    ALL_FONT_SCRIPTS(WEBKIT_WEBPREFS_FONTS_MATH)
    ALL_FONT_SCRIPTS(WEBKIT_WEBPREFS_FONTS_SANSERIF)
    ALL_FONT_SCRIPTS(WEBKIT_WEBPREFS_FONTS_SERIF)
    ALL_FONT_SCRIPTS(WEBKIT_WEBPREFS_FONTS_STANDARD)
});
#undef EXPAND_SCRIPT_FONT
#undef ALL_FONT_SCRIPTS

static_assert(std::ranges::adjacent_find(kFontFamilyPrefNames,
                                        std::greater_equal<>()) ==
              kFontFamilyPrefNames.end());

}  // namespace prefs

#endif  // CHROME_COMMON_PREF_FONT_FAMILY_NAMES_H_
