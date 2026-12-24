// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_METRICS_FRAME_SORTER_H_
#define CC_METRICS_FRAME_SORTER_H_

#include <stddef.h>
#include <stdint.h>

#include "base/containers/ring_buffer.h"
#include "cc/cc_export.h"
#include "cc/metrics/frame_info.h"

namespace cc {

// Keeps the final state of the most recently finished frames, for the FPS meter
// and the average throughput.
class CC_EXPORT FrameSorter {
 public:
  FrameSorter();
  ~FrameSorter();

  FrameSorter(const FrameSorter&) = delete;
  FrameSorter& operator=(const FrameSorter&) = delete;

  void AddFrameInfoToBuffer(const FrameInfo& frame_info);

  // Ring buffer which keeps a state shorthand of recently finished frames.
  typedef base::RingBuffer<FrameInfo::FrameFinalState, 180> RingBufferType;
  RingBufferType::Iterator Begin() const { return ring_buffer_.Begin(); }
  // `End()` points to the last frame state, not past it.
  RingBufferType::Iterator End() const { return ring_buffer_.End(); }

  size_t frame_history_size() const { return ring_buffer_.BufferSize(); }

  uint32_t GetAverageThroughput() const;

  void Reset();

 private:
  RingBufferType ring_buffer_;
};

}  // namespace cc

#endif  // CC_METRICS_FRAME_SORTER_H_
