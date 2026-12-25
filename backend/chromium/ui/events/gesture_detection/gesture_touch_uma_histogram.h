// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_EVENTS_GESTURE_DETECTION_GESTURE_TOUCH_UMA_HISTOGRAM_H_
#define UI_EVENTS_GESTURE_DETECTION_GESTURE_TOUCH_UMA_HISTOGRAM_H_

#include "ui/events/gesture_detection/gesture_detection_export.h"
#include "ui/events/gesture_detection/gesture_event_data.h"
#include "ui/events/velocity_tracker/motion_event.h"

namespace ui {
// Records some touch/gesture event specific details (e.g. what gestures are
// targetted to which components etc.)
class GESTURE_DETECTION_EXPORT GestureTouchUMAHistogram {
 public:
  void RecordTouchEvent(const ui::MotionEvent& event);

 private:

  // The first touch point's tool type.
  ui::MotionEvent::ToolType tool_type_ = ui::MotionEvent::ToolType::UNKNOWN;
  // The first touch point's initial location.
  gfx::Point start_touch_position_;
  // The maximum distance the first touch point travelled from its starting
  // location in pixels.
  float max_distance_from_start_squared_ = 0.f;
  bool is_single_finger_ = false;
};

}  // namespace ui

#endif  // UI_EVENTS_GESTURE_DETECTION_GESTURE_TOUCH_UMA_HISTOGRAM_H_
