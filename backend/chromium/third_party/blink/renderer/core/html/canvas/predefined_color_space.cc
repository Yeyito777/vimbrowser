// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/html/canvas/predefined_color_space.h"

#include "third_party/blink/renderer/bindings/core/v8/v8_predefined_color_space.h"
#include "third_party/blink/renderer/platform/wtf/text/strcat.h"

namespace blink {

bool ValidateAndConvertColorSpace(const V8PredefinedColorSpace& v8_color_space,
                                  PredefinedColorSpace& color_space,
                                  ExceptionState& exception_state) {
  switch (v8_color_space.AsEnum()) {
    case V8PredefinedColorSpace::Enum::kSRGB:
      color_space = PredefinedColorSpace::kSRGB;
      return true;
    case V8PredefinedColorSpace::Enum::kDisplayP3:
      color_space = PredefinedColorSpace::kP3;
      return true;
    default:
      exception_state.ThrowTypeError(StrCat(
          {"The provided value '", v8_color_space.AsStringView(),
           "' is not a valid enum value of the type PredefinedColorSpace."}));
      return false;
  }
}

V8PredefinedColorSpace PredefinedColorSpaceToV8(
    PredefinedColorSpace color_space) {
  switch (color_space) {
    case PredefinedColorSpace::kSRGB:
      return V8PredefinedColorSpace(V8PredefinedColorSpace::Enum::kSRGB);
    case PredefinedColorSpace::kRec2020:
      return V8PredefinedColorSpace(V8PredefinedColorSpace::Enum::kRec2020);
    case PredefinedColorSpace::kP3:
      return V8PredefinedColorSpace(V8PredefinedColorSpace::Enum::kDisplayP3);
    case PredefinedColorSpace::kRec2100HLG:
      return V8PredefinedColorSpace(V8PredefinedColorSpace::Enum::kRec2100Hlg);
    case PredefinedColorSpace::kRec2100PQ:
      return V8PredefinedColorSpace(V8PredefinedColorSpace::Enum::kRec2100Pq);
    case PredefinedColorSpace::kSRGBLinear:
      return V8PredefinedColorSpace(V8PredefinedColorSpace::Enum::kSRGBLinear);
    case PredefinedColorSpace::kDisplayP3Linear:
      return V8PredefinedColorSpace(
          V8PredefinedColorSpace::Enum::kDisplayP3Linear);
    case PredefinedColorSpace::kRec2100Linear:
      return V8PredefinedColorSpace(
          V8PredefinedColorSpace::Enum::kRec2100Linear);
  }
}

}  // namespace blink
