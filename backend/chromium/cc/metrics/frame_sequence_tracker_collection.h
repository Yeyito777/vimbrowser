// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_METRICS_FRAME_SEQUENCE_TRACKER_COLLECTION_H_
#define CC_METRICS_FRAME_SEQUENCE_TRACKER_COLLECTION_H_

#include <stddef.h>

#include <array>
#include <bitset>
#include <map>
#include <optional>

#include "base/time/time.h"
#include "cc/cc_export.h"
#include "cc/metrics/frame_info.h"

namespace cc {

// The smooth effects a compositor can be running.
enum class FrameSequenceTrackerType {
  kCompositorAnimation,
  kMainThreadAnimation,
  kPinchZoom,
  kRAF,
  kTouchScroll,
  kWheelScroll,
  kScrollbarScroll,
  kCanvasAnimation,
  kJSAnimation,
  kCompositorRasterAnimation,
  kCompositorNativeAnimation,
  kMaxType
};

using ActiveTrackers =
    std::bitset<static_cast<size_t>(FrameSequenceTrackerType::kMaxType)>;

inline bool HasMainThreadAnimation(const ActiveTrackers& trackers) {
  return trackers.test(static_cast<size_t>(
             FrameSequenceTrackerType::kMainThreadAnimation)) ||
         trackers.test(
             static_cast<size_t>(FrameSequenceTrackerType::kCanvasAnimation)) ||
         trackers.test(
             static_cast<size_t>(FrameSequenceTrackerType::kJSAnimation)) ||
         trackers.test(static_cast<size_t>(FrameSequenceTrackerType::kRAF));
}

inline bool HasCompositorThreadAnimation(const ActiveTrackers& trackers) {
  return trackers.test(static_cast<size_t>(
             FrameSequenceTrackerType::kCompositorAnimation)) ||
         trackers.test(static_cast<size_t>(
             FrameSequenceTrackerType::kCompositorRasterAnimation)) ||
         trackers.test(static_cast<size_t>(
             FrameSequenceTrackerType::kCompositorNativeAnimation));
}

// Knows which smooth effects (scrolls, animations, pinches) are running, and
// which thread drives them. A frame that misses an update of a running effect
// is a dropped frame.
class CC_EXPORT FrameSequenceTrackerCollection {
 public:
  explicit FrameSequenceTrackerCollection(bool is_single_threaded);
  ~FrameSequenceTrackerCollection();

  FrameSequenceTrackerCollection(const FrameSequenceTrackerCollection&) =
      delete;
  FrameSequenceTrackerCollection& operator=(
      const FrameSequenceTrackerCollection&) = delete;

  // These do nothing if the sequence is already running.
  void StartSequence(FrameSequenceTrackerType type);
  void StartScrollSequence(
      FrameSequenceTrackerType type,
      FrameInfo::SmoothEffectDrivingThread scrolling_thread);

  // Does nothing if the sequence isn't running. `type` can be `kMaxType`, for
  // scrolls that aren't tracked.
  void StopSequence(FrameSequenceTrackerType type);

  ActiveTrackers GetActiveTrackers() const;
  FrameInfo::SmoothThread GetSmoothThreadAtTime(
      base::TimeTicks timestamp) const;
  FrameInfo::SmoothEffectDrivingThread GetScrollThreadAtTime(
      base::TimeTicks timestamp) const;
  FrameInfo::SmoothEffectDrivingThread GetScrollingThread() const {
    return scrolling_thread_;
  }
  FrameInfo::SmoothThread GetSmoothThread() const;

 private:
  using DrivingThread = FrameInfo::SmoothEffectDrivingThread;

  // Sets or clears the thread that drives `type`.
  void SetSequence(FrameSequenceTrackerType type,
                   std::optional<DrivingThread> thread);
  void SetScrollingThread(DrivingThread thread);

  const bool is_single_threaded_;

  // The thread that drives each running sequence.
  std::array<std::optional<DrivingThread>,
             static_cast<size_t>(FrameSequenceTrackerType::kMaxType)>
      sequences_;
  DrivingThread scrolling_thread_ = DrivingThread::kUnknown;

  // Sorted histories of the last 3 seconds. The value of element i was current
  // from the timestamp of element i-1 until the timestamp of element i.
  std::map<base::TimeTicks, FrameInfo::SmoothThread> smooth_thread_history_;
  std::map<base::TimeTicks, DrivingThread> scroll_thread_history_;
};

}  // namespace cc

#endif  // CC_METRICS_FRAME_SEQUENCE_TRACKER_COLLECTION_H_
