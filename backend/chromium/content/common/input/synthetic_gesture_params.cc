// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/common/input/synthetic_gesture_params.h"

namespace content {

SyntheticGestureParams::SyntheticGestureParams()
    : gesture_source_type(mojom::GestureSourceType::kDefaultInput) {}

SyntheticGestureParams::SyntheticGestureParams(
    const SyntheticGestureParams& other) = default;

SyntheticGestureParams::~SyntheticGestureParams() {}

}  // namespace content
