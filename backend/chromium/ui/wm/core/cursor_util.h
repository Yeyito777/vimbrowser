// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_WM_CORE_CURSOR_UTIL_H_
#define UI_WM_CORE_CURSOR_UTIL_H_

#include <optional>

#include "base/component_export.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/cursor/mojom/cursor_type.mojom-shared.h"
#include "ui/display/display.h"

class SkBitmap;

namespace gfx {
class Point;
}

namespace ui {
struct CursorData;
}  // namespace ui

namespace wm {

// Draws the cursor for `type`. If `target_cursor_size_in_px` is present, the
// bitmap and hotspot match that size, otherwise they match `scale`. Both are in
// physical pixels. The wait and progress cursors do not move: X11 always has a
// platform cursor for them, so this drawing only appears in captured video.
COMPONENT_EXPORT(UI_WM)
std::optional<ui::CursorData> GetCursorData(
    ui::mojom::CursorType type,
    float scale,
    std::optional<int> target_cursor_size_in_px,
    display::Display::Rotation rotation,
    SkColor color);

// Scale and rotate the cursor's bitmap and hotpoint.
// `bitmap_in_out` and `hotpoint_in_out` are used as
// both input and output.
COMPONENT_EXPORT(UI_WM)
void ScaleAndRotateCursorBitmapAndHotpoint(float scale,
                                           display::Display::Rotation rotation,
                                           SkBitmap* bitmap_in_out,
                                           gfx::Point* hotpoint_in_out);

// Applies `cursor_color` on black pixels only and recolors `bitmap`.
// Used for cursors that are not drawn by `GetCursorData`.
COMPONENT_EXPORT(UI_WM)
SkBitmap GetColorAdjustedBitmap(const SkBitmap& bitmap, SkColor cursor_color);

}  // namespace wm

#endif  // UI_WM_CORE_CURSOR_UTIL_H_
