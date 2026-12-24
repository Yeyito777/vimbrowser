// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gfx/geometry/rect_conversions.h"

#include <algorithm>
#include <cmath>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"

namespace gfx {

namespace {

int FloorIgnoringError(float f, float error) {
  int rounded = base::ClampRound(f);
  return std::abs(rounded - f) < error ? rounded : base::ClampFloor(f);
}

int CeilIgnoringError(float f, float error) {
  int rounded = base::ClampRound(f);
  return std::abs(rounded - f) < error ? rounded : base::ClampCeil(f);
}

}  // anonymous namespace

Rect ToEnclosingRect(const RectF& r) {
  int left = base::ClampFloor(r.x());
  int right = r.width() ? base::ClampCeil(r.right()) : left;
  int top = base::ClampFloor(r.y());
  int bottom = r.height() ? base::ClampCeil(r.bottom()) : top;

  Rect result;
  result.SetByBounds(left, top, right, bottom);
  return result;
}

Rect ToEnclosingRectIgnoringError(const RectF& r, float error) {
  int left = FloorIgnoringError(r.x(), error);
  int right = r.width() ? CeilIgnoringError(r.right(), error) : left;
  int top = FloorIgnoringError(r.y(), error);
  int bottom = r.height() ? CeilIgnoringError(r.bottom(), error) : top;

  Rect result;
  result.SetByBounds(left, top, right, bottom);
  return result;
}

Rect ToEnclosedRect(const RectF& rect) {
  Rect result;
  result.SetByBounds(base::ClampCeil(rect.x()), base::ClampCeil(rect.y()),
                     base::ClampFloor(rect.right()),
                     base::ClampFloor(rect.bottom()));
  return result;
}

Rect ToEnclosedRectIgnoringError(const RectF& r, float error) {
  int left = CeilIgnoringError(r.x(), error);
  int right = r.width() ? FloorIgnoringError(r.right(), error) : left;
  int top = CeilIgnoringError(r.y(), error);
  int bottom = r.height() ? FloorIgnoringError(r.bottom(), error) : top;

  Rect result;
  result.SetByBounds(left, top, right, bottom);
  return result;
}

gfx::Rect ToRoundedRect(const gfx::RectF& rect) {
  int left = base::ClampRound(rect.x());
  int top = base::ClampRound(rect.y());
  int right = base::ClampRound(rect.right());
  int bottom = base::ClampRound(rect.bottom());
  gfx::Rect result;
  result.SetByBounds(left, top, right, bottom);
  return result;
}

}  // namespace gfx
