// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/viz/service/frame_sinks/frame_sink_throttler.h"

#include "components/viz/common/constants.h"
#include "media/filters/video_cadence_estimator.h"

namespace viz {

void FrameSinkThrottler::SetAllowThrottling(bool allowed) {
  if (throttling_allowed_ == allowed) {
    return;
  }
  throttling_allowed_ = allowed;
  UpdateBeginFrameInterval();
}

void FrameSinkThrottler::SetCadenceThrottleInterval(base::TimeDelta interval) {
  if (cadence_throttle_interval_ == interval) {
    return;
  }
  cadence_throttle_interval_ = interval;
  UpdateBeginFrameInterval();
}

void FrameSinkThrottler::SetLastKnownVsync(base::TimeDelta interval) {
  if (last_known_vsync_interval_ == interval) {
    return;
  }
  last_known_vsync_interval_ = interval;
  UpdateBeginFrameInterval();
}

void FrameSinkThrottler::UpdateBeginFrameInterval() {
  begin_frame_interval_ = throttling_allowed_ && IsThrottledBySimpleCadence()
                              ? cadence_throttle_interval_
                              : base::TimeDelta();
}

bool FrameSinkThrottler::IsThrottledBySimpleCadence() const {
  if (!cadence_throttle_interval_.is_positive()) {
    return false;
  }

  // If we don't know the vsync interval we cannot check for simple cadence,
  // so we just assume it is safe to throttle.
  if (!last_known_vsync_interval_.is_positive()) {
    return true;
  }

  return media::VideoCadenceEstimator::HasSimpleCadence(
      last_known_vsync_interval_, cadence_throttle_interval_,
      kMaxTimeUntilNextGlitch);
}

}  // namespace viz
