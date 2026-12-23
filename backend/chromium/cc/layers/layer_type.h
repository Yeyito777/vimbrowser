// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_LAYERS_LAYER_TYPE_H_
#define CC_LAYERS_LAYER_TYPE_H_

#include <stdint.h>

namespace cc {

// Enumerates the concrete subclasses of cc::LayerImpl.
enum class LayerType : uint8_t {
  kLayer,
  kSolidColor,
  kTexture,
  kSurface,
  kPicture,
  kMirror,
  kHeadsUpDisplay,
  kUIResource,
  kNinePatch,
  kSolidColorScrollbar,
  kPaintedScrollbar,
  kNinePatchThumbScrollbar,
  kVideo,
  kViewTransitionContent,
};

}  // namespace cc

#endif  // CC_LAYERS_LAYER_TYPE_H_
