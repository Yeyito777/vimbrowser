// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cc/metrics/frame_sorter.h"

namespace cc {

FrameSorter::FrameSorter() = default;
FrameSorter::~FrameSorter() = default;

void FrameSorter::AddFrameInfoToBuffer(const FrameInfo& frame_info) {
  ring_buffer_.SaveToBuffer(frame_info.final_state);
}

void FrameSorter::Reset() {
  ring_buffer_.Clear();
}

uint32_t FrameSorter::GetAverageThroughput() const {
  size_t good_frames = 0;
  for (auto it = End(); it; --it) {
    if (**it == FrameInfo::FrameFinalState::kPresentedAll ||
        **it == FrameInfo::FrameFinalState::kPresentedPartialOldMain ||
        **it == FrameInfo::FrameFinalState::kPresentedPartialNewMain) {
      ++good_frames;
    }
  }
  double throughput = 100. * good_frames / ring_buffer_.BufferSize();
  return static_cast<uint32_t>(throughput);
}

}  // namespace cc
