// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cc/metrics/frame_sequence_tracker_collection.h"

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"

namespace cc {

namespace {

using DrivingThread = FrameInfo::SmoothEffectDrivingThread;

bool IsScrollType(FrameSequenceTrackerType type) {
  return type == FrameSequenceTrackerType::kTouchScroll ||
         type == FrameSequenceTrackerType::kWheelScroll ||
         type == FrameSequenceTrackerType::kScrollbarScroll;
}

DrivingThread GetThreadForNonScrollType(FrameSequenceTrackerType type) {
  switch (type) {
    case FrameSequenceTrackerType::kCompositorAnimation:
    case FrameSequenceTrackerType::kCompositorNativeAnimation:
    case FrameSequenceTrackerType::kCompositorRasterAnimation:
    case FrameSequenceTrackerType::kPinchZoom:
      return DrivingThread::kCompositor;

    case FrameSequenceTrackerType::kMainThreadAnimation:
    case FrameSequenceTrackerType::kRAF:
    case FrameSequenceTrackerType::kCanvasAnimation:
    case FrameSequenceTrackerType::kJSAnimation:
      return DrivingThread::kMain;

    case FrameSequenceTrackerType::kTouchScroll:
    case FrameSequenceTrackerType::kWheelScroll:
    case FrameSequenceTrackerType::kScrollbarScroll:
    case FrameSequenceTrackerType::kMaxType:
      NOTREACHED();
  }
}

// Notes in `history` that `old_value` was current until now.
template <typename T>
void AddToHistory(std::map<base::TimeTicks, T>& history, T old_value) {
  const base::TimeTicks now = base::TimeTicks::Now();
  history.erase(history.begin(), history.lower_bound(now - base::Seconds(3)));
  history.emplace(now, old_value);
}

template <typename T>
T GetValueAtTime(const std::map<base::TimeTicks, T>& history,
                 base::TimeTicks timestamp,
                 T current_value) {
  auto it = history.lower_bound(timestamp);
  return it == history.end() ? current_value : it->second;
}

}  // namespace

FrameSequenceTrackerCollection::FrameSequenceTrackerCollection(
    bool is_single_threaded)
    : is_single_threaded_(is_single_threaded) {}

FrameSequenceTrackerCollection::~FrameSequenceTrackerCollection() = default;

void FrameSequenceTrackerCollection::StartSequence(
    FrameSequenceTrackerType type) {
  DCHECK(!IsScrollType(type));
  if (is_single_threaded_ || sequences_[static_cast<size_t>(type)]) {
    return;
  }
  SetSequence(type, GetThreadForNonScrollType(type));
}

void FrameSequenceTrackerCollection::StartScrollSequence(
    FrameSequenceTrackerType type,
    FrameInfo::SmoothEffectDrivingThread scrolling_thread) {
  DCHECK(IsScrollType(type));
  DCHECK_NE(scrolling_thread, DrivingThread::kUnknown);
  if (is_single_threaded_) {
    return;
  }
  SetScrollingThread(scrolling_thread);
  SetSequence(type, scrolling_thread);
}

void FrameSequenceTrackerCollection::StopSequence(
    FrameSequenceTrackerType type) {
  if (type == FrameSequenceTrackerType::kMaxType) {
    return;
  }
  if (IsScrollType(type)) {
    SetScrollingThread(DrivingThread::kUnknown);
  }
  if (sequences_[static_cast<size_t>(type)]) {
    SetSequence(type, std::nullopt);
  }
}

ActiveTrackers FrameSequenceTrackerCollection::GetActiveTrackers() const {
  ActiveTrackers active_trackers;
  for (size_t i = 0; i < sequences_.size(); ++i) {
    active_trackers[i] = sequences_[i].has_value();
  }
  return active_trackers;
}

FrameInfo::SmoothThread FrameSequenceTrackerCollection::GetSmoothThreadAtTime(
    base::TimeTicks timestamp) const {
  return GetValueAtTime(smooth_thread_history_, timestamp, GetSmoothThread());
}

FrameInfo::SmoothEffectDrivingThread
FrameSequenceTrackerCollection::GetScrollThreadAtTime(
    base::TimeTicks timestamp) const {
  return GetValueAtTime(scroll_thread_history_, timestamp, scrolling_thread_);
}

FrameInfo::SmoothThread FrameSequenceTrackerCollection::GetSmoothThread()
    const {
  bool main = false;
  bool compositor = false;
  bool raster = false;
  for (const std::optional<DrivingThread>& thread : sequences_) {
    main |= thread == DrivingThread::kMain;
    compositor |= thread == DrivingThread::kCompositor;
    raster |= thread == DrivingThread::kRaster;
  }
  if (main) {
    return compositor ? FrameInfo::SmoothThread::kSmoothBoth
                      : FrameInfo::SmoothThread::kSmoothMain;
  }
  if (raster) {
    return FrameInfo::SmoothThread::kSmoothRaster;
  }
  return compositor ? FrameInfo::SmoothThread::kSmoothCompositor
                    : FrameInfo::SmoothThread::kSmoothNone;
}

void FrameSequenceTrackerCollection::SetSequence(
    FrameSequenceTrackerType type,
    std::optional<DrivingThread> thread) {
  const FrameInfo::SmoothThread old_smooth_thread = GetSmoothThread();
  sequences_[static_cast<size_t>(type)] = thread;
  if (GetSmoothThread() != old_smooth_thread) {
    AddToHistory(smooth_thread_history_, old_smooth_thread);
  }
}

void FrameSequenceTrackerCollection::SetScrollingThread(DrivingThread thread) {
  if (scrolling_thread_ != thread) {
    AddToHistory(scroll_thread_history_, scrolling_thread_);
    scrolling_thread_ = thread;
  }
}

}  // namespace cc
