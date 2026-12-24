// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VIZ_SERVICE_FRAME_SINKS_FRAME_SINK_OBSERVER_H_
#define COMPONENTS_VIZ_SERVICE_FRAME_SINKS_FRAME_SINK_OBSERVER_H_

#include "components/viz/common/quads/compositor_frame_metadata.h"

namespace viz {

class FrameSinkObserver {
 public:
  virtual ~FrameSinkObserver() = default;

  // Called when ViewTransition identified by `transition_token` has had its
  // Save directive fulfilled.
  virtual void OnViewTransitionSaved(
      const blink::ViewTransitionToken& transition_token) {}
};

}  // namespace viz

#endif  // COMPONENTS_VIZ_SERVICE_FRAME_SINKS_FRAME_SINK_OBSERVER_H_
