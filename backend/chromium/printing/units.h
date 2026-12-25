// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef PRINTING_UNITS_H_
#define PRINTING_UNITS_H_

#include "build/build_config.h"

namespace printing {

// Length of an inch in 0.001mm unit.
inline constexpr int kMicronsPerInch = 25400;

// Length of an inch in CSS's 1pt unit.
// http://dev.w3.org/csswg/css3-values/#absolute-length-units-cm-mm.-in-pt-pc
inline constexpr int kPointsPerInch = 72;

// Length of an inch in CSS's 1px unit.
// http://dev.w3.org/csswg/css3-values/#the-px-unit
inline constexpr int kPixelsPerInch = 96;


// Converts from one unit system to another using integer arithmetics.
int ConvertUnit(float value, int old_unit, int new_unit);

// Converts from one unit system to another using floats.
float ConvertUnitFloat(float value, float old_unit, float new_unit);

}  // namespace printing

#endif  // PRINTING_UNITS_H_
