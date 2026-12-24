// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/public/renderer/window_features_converter.h"

// This converter only converts WebWindowFeatures members
// which should be used across process boundaries.
// All the members of WebWindowFeatures are listed in web_window_features.h,
// and classified to two groups, one is transferred by this converter
// and one is not.

namespace content {

blink::mojom::WindowFeaturesPtr ConvertWebWindowFeaturesToMojoWindowFeatures(
    const blink::WebWindowFeatures& web_window_features) {
  blink::mojom::WindowFeaturesPtr result = blink::mojom::WindowFeatures::New();
  result->bounds.set_x(web_window_features.x);
  result->has_x = web_window_features.x_set;
  result->bounds.set_y(web_window_features.y);
  result->has_y = web_window_features.y_set;
  result->bounds.set_width(web_window_features.width);
  result->has_width = web_window_features.width_set;
  result->bounds.set_height(web_window_features.height);
  result->has_height = web_window_features.height_set;
  result->is_popup = web_window_features.is_popup;
  return result;
}

}  // namespace content
