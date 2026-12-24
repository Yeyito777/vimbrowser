// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cc/metrics/frame_info.h"

namespace cc {

bool FrameInfo::IsDroppedAffectingSmoothness() const {
  switch (smooth_thread) {
    case SmoothThread::kSmoothNone:
    case SmoothThread::kSmoothRaster:
      return false;

    case SmoothThread::kSmoothCompositor:
      return final_state == FrameFinalState::kDropped;

    case SmoothThread::kSmoothMain:
    case SmoothThread::kSmoothBoth:
      // A frame that shows an older main-thread update than this one's is a
      // drop for the main thread. `kPresentedPartialNewMain` isn't: it did
      // include a new main-thread update.
      return final_state == FrameFinalState::kDropped ||
             final_state == FrameFinalState::kPresentedPartialOldMain;
  }
}

}  // namespace cc
