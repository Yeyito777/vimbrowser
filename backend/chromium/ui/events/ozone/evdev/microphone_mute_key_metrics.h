// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_EVENTS_OZONE_EVDEV_MICROPHONE_MUTE_KEY_METRICS_H_
#define UI_EVENTS_OZONE_EVDEV_MICROPHONE_MUTE_KEY_METRICS_H_

#include "base/component_export.h"
#include "ui/events/devices/input_device.h"

namespace ui {
class COMPONENT_EXPORT(EVDEV) MicrophoneMuteKeyMetrics {
 public:
  MicrophoneMuteKeyMetrics(const InputDevice& input_device,
                           const bool has_keyboard);
  ~MicrophoneMuteKeyMetrics() = default;

 private:
  const unsigned int vendor_id_;
  const bool has_keyboard_;
};

}  // namespace ui

#endif  // UI_EVENTS_OZONE_EVDEV_MICROPHONE_MUTE_KEY_METRICS_H_
