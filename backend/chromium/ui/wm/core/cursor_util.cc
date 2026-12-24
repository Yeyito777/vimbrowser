// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/wm/core/cursor_util.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "skia/ext/image_operations.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkImageFilter.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkRect.h"
#include "third_party/skia/include/effects/SkImageFilters.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/cursor/mojom/cursor_type.mojom-shared.h"
#include "ui/display/display_transform.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "ui/gfx/skbitmap_operations.h"
#include "ui/wm/core/cursor_art.h"

namespace wm {

namespace {

using ::ui::mojom::CursorType;

// Converts the SkBitmap to use a different alpha type. Returns true if bitmap
// was modified, otherwise returns false.
bool ConvertSkBitmapAlphaType(SkBitmap* bitmap, SkAlphaType alpha_type) {
  if (bitmap->info().alphaType() == alpha_type) {
    return false;
  }

  // Copy the bitmap into a temporary buffer. This will convert alpha type.
  SkImageInfo image_info =
      SkImageInfo::MakeN32(bitmap->width(), bitmap->height(), alpha_type);
  size_t info_row_bytes = image_info.minRowBytes();
  std::vector<char> buffer(image_info.computeByteSize(info_row_bytes));
  bitmap->readPixels(image_info, &buffer[0], info_row_bytes, 0, 0);
  // Read the temporary buffer back into the original bitmap.
  bitmap->reset();
  bitmap->allocPixels(image_info);
  // this memcpy call assumes bitmap->rowBytes() == info_row_bytes
  UNSAFE_TODO(memcpy(bitmap->getPixels(), &buffer[0], buffer.size()));

  return true;
}

// Only rotate the cursor's hotpoint. |hotpoint_in_out| is used as
// both input and output. |cursor_bitmap_width| and |cursor_bitmap_height|
// should be the width and height of the cursor before bitmap rotation.
void RotateCursorHotpoint(display::Display::Rotation rotation,
                          int cursor_bitmap_width,
                          int cursor_bitmap_height,
                          gfx::Point* hotpoint_in_out) {
  switch (rotation) {
    case display::Display::ROTATE_0:
      break;
    case display::Display::ROTATE_90:
      hotpoint_in_out->SetPoint(cursor_bitmap_height - hotpoint_in_out->y(),
                                hotpoint_in_out->x());
      break;
    case display::Display::ROTATE_180:
      hotpoint_in_out->SetPoint(cursor_bitmap_width - hotpoint_in_out->x(),
                                cursor_bitmap_height - hotpoint_in_out->y());
      break;
    case display::Display::ROTATE_270:
      hotpoint_in_out->SetPoint(hotpoint_in_out->y(),
                                cursor_bitmap_width - hotpoint_in_out->x());
      break;
  }
}

// Rotate the cursor's bitmap and hotpoint.
// |bitmap_in_out| and |hotpoint_in_out| are used as
// both input and output.
void RotateCursorBitmapAndHotpoint(display::Display::Rotation rotation,
                                   SkBitmap* bitmap_in_out,
                                   gfx::Point* hotpoint_in_out) {
  if (hotpoint_in_out) {
    RotateCursorHotpoint(rotation, bitmap_in_out->width(),
                         bitmap_in_out->height(), hotpoint_in_out);
  }

  // SkBitmapOperations::Rotate() needs the bitmap to have premultiplied alpha.
  DCHECK(rotation == display::Display::ROTATE_0 ||
         bitmap_in_out->info().alphaType() != kUnpremul_SkAlphaType);

  switch (rotation) {
    case display::Display::ROTATE_0:
      break;
    case display::Display::ROTATE_90:
      *bitmap_in_out = SkBitmapOperations::Rotate(
          *bitmap_in_out, SkBitmapOperations::ROTATION_90_CW);
      break;
    case display::Display::ROTATE_180:
      *bitmap_in_out = SkBitmapOperations::Rotate(
          *bitmap_in_out, SkBitmapOperations::ROTATION_180_CW);
      break;
    case display::Display::ROTATE_270:
      *bitmap_in_out = SkBitmapOperations::Rotate(
          *bitmap_in_out, SkBitmapOperations::ROTATION_270_CW);
      break;
  }
}

SkPath MakeCursorPath(const CursorShape& shape) {
  SkPathBuilder path;
  auto points = base::span(kCursorPoints).subspan(shape.first_point);
  auto next = [&points] {
    const SkPoint point = {points[0] / kCursorPointDenominator,
                           points[1] / kCursorPointDenominator};
    points = points.subspan<2>();
    return point;
  };
  for (const char verb : std::string_view(kCursorVerbs)
                             .substr(shape.first_verb, shape.verb_count)) {
    switch (verb) {
      case 'M':
        path.moveTo(next());
        break;
      case 'L':
        path.lineTo(next());
        break;
      case 'C': {
        const SkPoint control1 = next();
        const SkPoint control2 = next();
        path.cubicTo(control1, control2, next());
        break;
      }
      case 'Z':
        path.close();
        break;
      case 'O': {
        const SkPoint top_left = next();
        const SkPoint bottom_right = next();
        path.addOval(SkRect::MakeLTRB(top_left.x(), top_left.y(),
                                      bottom_right.x(), bottom_right.y()));
        break;
      }
      default:
        NOTREACHED();
    }
  }
  return path.detach();
}

// Draws `art` into the square from (0, 0) to (kCursorArtSize, kCursorArtSize).
void DrawCursorArt(const CursorArt& art,
                   SkColor cursor_color,
                   SkCanvas* canvas) {
  struct Draw {
    SkPath path;
    SkPaint paint;
    SkMatrix matrix;
  };
  std::vector<Draw> draws;
  SkRect bounds = SkRect::MakeEmpty();
  for (const CursorShape& shape :
       base::span(kCursorShapes).subspan(art.first_shape, art.shape_count)) {
    Draw draw;
    draw.path = MakeCursorPath(shape);
    draw.matrix = SkMatrix::Translate(shape.x, shape.y) *
                  SkMatrix::Scale(shape.scale_x, shape.scale_y);
    draw.paint.setAntiAlias(true);
    draw.paint.setColor(shape.takes_cursor_color &&
                                cursor_color != ui::kDefaultCursorColor
                            ? cursor_color
                            : shape.color);
    if (shape.stroke_width > 0) {
      draw.paint.setStyle(SkPaint::kStroke_Style);
      draw.paint.setStrokeWidth(shape.stroke_width);
      if (shape.round_cap) {
        draw.paint.setStrokeCap(SkPaint::kRound_Cap);
      }
    }
    SkRect shape_bounds = draw.path.computeTightBounds();
    shape_bounds = draw.paint.computeFastBounds(shape_bounds, &shape_bounds);
    bounds.join(draw.matrix.mapRect(shape_bounds));
    draws.push_back(std::move(draw));
  }

  SkAutoCanvasRestore restore(canvas, /*doSave=*/true);
  if (art.has_shadow) {
    // The shapes cast a soft shadow one unit down. The result casts another
    // one in place, which darkens the outline.
    //
    // The layer bounds are not only an optimization. They affect how Skia
    // antialiases curves near the edge of a layer.
    constexpr SkColor kShadowColor = SkColorSetARGB(51, 0, 0, 0);
    constexpr float kShadowSigma = 0.3f;
    constexpr SkVector kShadowOffset = {0.156434f, 0.987688f};
    SkPaint offset_shadow;
    offset_shadow.setImageFilter(SkImageFilters::DropShadow(
        kShadowOffset.x(), kShadowOffset.y(), kShadowSigma, kShadowSigma,
        kShadowColor, /*input=*/nullptr));
    SkPaint centered_shadow;
    centered_shadow.setImageFilter(SkImageFilters::DropShadow(
        0, 0, kShadowSigma, kShadowSigma, kShadowColor, /*input=*/nullptr));
    canvas->saveLayer(offset_shadow.getImageFilter()->computeFastBounds(bounds),
                      &centered_shadow);
    canvas->saveLayer(bounds, &offset_shadow);
  }
  for (const Draw& draw : draws) {
    SkAutoCanvasRestore restore_matrix(canvas, /*doSave=*/true);
    canvas->concat(draw.matrix);
    canvas->drawPath(draw.path, draw.paint);
  }
}

struct CursorResourceData {
  CursorType type;
  CursorArt art;
  // The hotspot (in DIP) of the cursor.
  gfx::Point hotspot;
};

// Cursor resource data indexed by CursorType. Make sure to respect the order
// defined at ui/base/cursor/mojom/cursor_type.mojom.
constexpr auto kCursorResourceData =
    std::to_array<std::optional<CursorResourceData>>({
        {{CursorType::kPointer, kLeftPtrArt, {6, 4}}},
        {{CursorType::kCross, kCrosshairArt, {12, 12}}},
        {{CursorType::kHand, kHand2Art, {9, 3}}},
        {{CursorType::kIBeam, kXtermArt, {12, 12}}},
        {{CursorType::kWait, kThrobberArt, {12, 12}}},
        {{CursorType::kHelp, kHelpArt, {4, 4}}},
        {{CursorType::kEastResize, kSbHorizontalDoubleArrowArt, {12, 12}}},
        {{CursorType::kNorthResize, kSbVerticalDoubleArrowArt, {12, 12}}},
        {{CursorType::kNorthEastResize, kTopRightCornerArt, {12, 13}}},
        {{CursorType::kNorthWestResize, kTopLeftCornerArt, {12, 12}}},
        {{CursorType::kSouthResize, kSbVerticalDoubleArrowArt, {12, 12}}},
        {{CursorType::kSouthEastResize, kTopLeftCornerArt, {12, 12}}},
        {{CursorType::kSouthWestResize, kTopRightCornerArt, {12, 13}}},
        {{CursorType::kWestResize, kSbHorizontalDoubleArrowArt, {12, 12}}},
        {{CursorType::kNorthSouthResize, kSbVerticalDoubleArrowArt, {12, 12}}},
        {{CursorType::kEastWestResize, kSbHorizontalDoubleArrowArt, {12, 12}}},
        {{CursorType::kNorthEastSouthWestResize, kTopRightCornerArt, {12, 13}}},
        {{CursorType::kNorthWestSouthEastResize, kTopLeftCornerArt, {12, 12}}},
        {{CursorType::kColumnResize, kSbHorizontalDoubleArrowArt, {12, 12}}},
        {{CursorType::kRowResize, kSbVerticalDoubleArrowArt, {12, 12}}},
        /*CursorType::kMiddlePanning*/ {},
        /*CursorType::kEastPanning*/ {},
        /*CursorType::kNorthPanning*/ {},
        /*CursorType::kNorthEastPanning*/ {},
        /*CursorType::kNorthWestPanning*/ {},
        /*CursorType::kSouthPanning*/ {},
        /*CursorType::kSouthEastPanning*/ {},
        /*CursorType::kSouthWestPanning*/ {},
        /*CursorType::kWestPanning*/ {},
        {{CursorType::kMove, kMoveArt, {12, 12}}},
        {{CursorType::kVerticalText, kXtermHorizArt, {12, 12}}},
        {{CursorType::kCell, kCellArt, {12, 12}}},
        {{CursorType::kContextMenu, kContextMenuArt, {3, 4}}},
        {{CursorType::kAlias, kAliasArt, {6, 4}}},
        {{CursorType::kProgress, kThrobberArt, {12, 12}}},
        {{CursorType::kNoDrop, kNodropArt, {8, 7}}},
        {{CursorType::kCopy, kCopyArt, {8, 7}}},
        /*CursorType::kNone*/ {},
        {{CursorType::kNotAllowed, kNodropArt, {8, 7}}},
        {{CursorType::kZoomIn, kZoomInArt, {10, 10}}},
        {{CursorType::kZoomOut, kZoomOutArt, {10, 10}}},
        {{CursorType::kGrab, kFleurArt, {8, 4}}},
        {{CursorType::kGrabbing, kHand3Art, {8, 5}}},
        /*CursorType::kMiddlePanningVertical*/ {},
        /*CursorType::kMiddlePanningHorizontal*/ {},
        /*CursorType::kCustom*/ {},
        /*CursorType::kDndNone*/ {},
        /*CursorType::kDndMove*/ {},
        /*CursorType::kDndCopy*/ {},
        /*CursorType::kDndLink*/ {},
        {{CursorType::kEastWestNoResize,
          kSbHorizontalDoubleArrowBlockArt,
          {12, 14}}},
        {{CursorType::kNorthSouthNoResize,
          kSbVerticalDoubleArrowBlockArt,
          {10, 13}}},
        {{CursorType::kNorthEastSouthWestNoResize,
          kTopRightCornerBlockArt,
          {14, 14}}},
        {{CursorType::kNorthWestSouthEastNoResize,
          kTopLeftCornerBlockArt,
          {10, 14}}},
    });

static_assert(std::size(kCursorResourceData) ==
              static_cast<int>(CursorType::kMaxValue) + 1);

}  // namespace

std::optional<ui::CursorData> GetCursorData(
    CursorType type,
    float scale,
    std::optional<int> target_cursor_size_in_px,
    display::Display::Rotation rotation,
    SkColor color) {
  DCHECK_NE(type, CursorType::kCustom);

  // Not every type has a drawing.
  // TODO(crbug.com/40175364): kNull is treated as kPointer.
  const std::optional<CursorResourceData>& resource =
      kCursorResourceData[static_cast<int>(
          type == CursorType::kNull ? CursorType::kPointer : type)];
  if (type == CursorType::kNone || !resource) {
    return std::nullopt;
  }

  const gfx::Size cursor_size_in_dp(kCursorArtSize, kCursorArtSize);
  if (target_cursor_size_in_px) {
    // If `target_cursor_size_in_px` presents, use it to calculate scale.
    scale = static_cast<float>(target_cursor_size_in_px.value()) /
            static_cast<float>(cursor_size_in_dp.height());
  }
  const gfx::Size scaled_size = ScaleToRoundedSize(cursor_size_in_dp, scale);

  gfx::Point hotspot = gfx::ScaleToFlooredPoint(resource->hotspot, scale);
  RotateCursorHotpoint(rotation, scaled_size.width(), scaled_size.height(),
                       &hotspot);

  const gfx::Transform rotation_transform = display::CreateRotationTransform(
      rotation, gfx::SizeF(scaled_size.width(), scaled_size.height()));

  SkBitmap bitmap;
  bitmap.allocN32Pixels(scaled_size.width(), scaled_size.height());
  bitmap.eraseColor(SK_ColorTRANSPARENT);
  SkCanvas canvas(bitmap);
  canvas.concat(gfx::TransformToFlattenedSkMatrix(rotation_transform));
  canvas.scale(static_cast<float>(scaled_size.width()) / kCursorArtSize,
               static_cast<float>(scaled_size.height()) / kCursorArtSize);
  canvas.clipRect(SkRect::MakeWH(kCursorArtSize, kCursorArtSize));
  DrawCursorArt(resource->art, color, &canvas);
  bitmap.setImmutable();

  return ui::CursorData({std::move(bitmap)}, hotspot, scale);
}

void ScaleAndRotateCursorBitmapAndHotpoint(float scale,
                                           display::Display::Rotation rotation,
                                           SkBitmap* bitmap,
                                           gfx::Point* hotpoint) {
  if (scale < FLT_EPSILON) {
    NOTREACHED() << "Scale must be larger than 0.";
  }

  // SkBitmapOperations::Rotate() and skia::ImageOperations::Resize()
  // need the bitmap to have premultiplied alpha, so convert bitmap alpha type
  // if we are going to rotate or scale.
  bool was_converted = false;
  if ((rotation != display::Display::ROTATE_0 || scale != 1.0f) &&
      bitmap->info().alphaType() == kUnpremul_SkAlphaType) {
    ConvertSkBitmapAlphaType(bitmap, kPremul_SkAlphaType);
    was_converted = true;
  }

  RotateCursorBitmapAndHotpoint(rotation, bitmap, hotpoint);

  if (scale == 1.0f) {
    if (was_converted) {
      ConvertSkBitmapAlphaType(bitmap, kUnpremul_SkAlphaType);
    }
    return;
  }

  gfx::Size scaled_size = gfx::ScaleToFlooredSize(
      gfx::Size(bitmap->width(), bitmap->height()), scale);
  SkBitmap scaled_bitmap;
  // Use RESIZE_BEST to avoid blurry large cursor on external displays.
  // See crbug.com/1229231.
  scaled_bitmap =
      skia::ImageOperations::Resize(*bitmap, skia::ImageOperations::RESIZE_BEST,
                                    scaled_size.width(), scaled_size.height());

  if (was_converted) {
    ConvertSkBitmapAlphaType(&scaled_bitmap, kUnpremul_SkAlphaType);
  }

  *bitmap = scaled_bitmap;
  if (hotpoint) {
    *hotpoint = gfx::ScaleToFlooredPoint(*hotpoint, scale);
  }
}

SkBitmap GetColorAdjustedBitmap(const SkBitmap& bitmap, SkColor cursor_color) {
  // Recolor the black and greyscale parts of the image based on
  // `cursor_color`. Do not recolor pure white or tinted portions of the image,
  // this ensures we do not impact the colored portions of cursors or the
  // transition between the colored portion and white outline.
  // TODO(b:376929449): Programmatically find a way to recolor the white
  // parts in order to draw a black outline, but without impacting cursors
  // like noDrop which contained tinted portions. Or, add new assets with
  // black and white inverted for easier re-coloring.
  SkBitmap recolored;
  recolored.allocN32Pixels(bitmap.width(), bitmap.height());
  recolored.eraseARGB(0, 0, 0, 0);
  SkCanvas canvas(recolored);
  canvas.drawImage(bitmap.asImage(), 0, 0);
  color_utils::HSL cursor_hsl;
  color_utils::SkColorToHSL(cursor_color, &cursor_hsl);
  for (int y = 0; y < bitmap.height(); ++y) {
    for (int x = 0; x < bitmap.width(); ++x) {
      const SkColor color = bitmap.getColor(x, y);
      // If the alpha is lower than 1, it's transparent, skip it.
      if (SkColorGetA(color) < 1) {
        continue;
      }
      // Convert to HSL: We want to change the hue and saturation, and
      // map the lightness from 0-100 to cursor_hsl.l-100. This means that
      // things which were black (l=0) become the cursor color lightness, and
      // things which were white (l=100) stay white.
      color_utils::HSL hsl;
      color_utils::SkColorToHSL(color, &hsl);
      // If it has color, do not change it.
      if (hsl.s > 0.01) {
        continue;
      }
      color_utils::HSL result;
      result.h = cursor_hsl.h;
      result.s = cursor_hsl.s;
      result.l = hsl.l * (1 - cursor_hsl.l) + cursor_hsl.l;
      SkPaint paint;
      paint.setColor(color_utils::HSLToSkColor(result, SkColorGetA(color)));
      canvas.drawRect(SkRect::MakeXYWH(x, y, 1, 1), paint);
    }
  }
  return recolored;
}

}  // namespace wm
