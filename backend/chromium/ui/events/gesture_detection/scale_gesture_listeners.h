// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_EVENTS_GESTURE_DETECTION_SCALE_GESTURE_LISTENERS_H_
#define UI_EVENTS_GESTURE_DETECTION_SCALE_GESTURE_LISTENERS_H_

#include "ui/events/gesture_detection/gesture_detection_export.h"

namespace ui {

class MotionEvent;
class ScaleGestureDetector;

// Client through which |ScaleGestureDetector| signals scale detection.
class GESTURE_DETECTION_EXPORT ScaleGestureListener {
 public:
  virtual ~ScaleGestureListener() {}
  virtual bool OnScale(const ScaleGestureDetector& detector,
                       const MotionEvent& e) = 0;
  virtual bool OnScaleBegin(const ScaleGestureDetector& detector,
                            const MotionEvent& e) = 0;
  virtual void OnScaleEnd(const ScaleGestureDetector& detector,
                          const MotionEvent& e) = 0;
};

}  // namespace ui

#endif  // UI_EVENTS_GESTURE_DETECTION_SCALE_GESTURE_LISTENERS_H_
