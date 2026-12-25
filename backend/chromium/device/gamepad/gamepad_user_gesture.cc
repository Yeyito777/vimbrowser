// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "device/gamepad/gamepad_user_gesture.h"

#include <math.h>

#include <algorithm>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "device/gamepad/public/cpp/gamepads.h"

namespace {
// A big enough deadzone to detect accidental presses.
const float kAxisMoveAmountThreshold = 0.5;
}

namespace device {

bool GamepadsHaveUserGesture(const Gamepads& gamepads) {
  for (size_t i = 0; i < Gamepads::kItemsLengthCap; i++) {
    const Gamepad& pad = gamepads.items[i];

    // If the device is physically connected, then check the buttons and axes
    // to see if there is currently an intentional user action.
    if (pad.connected) {
      const auto buttons = base::span(pad.buttons).first(pad.buttons_length);
      for (const auto& button : buttons) {
        if (button.pressed) {
          return true;
        }
      }

      const auto axes = base::span(pad.axes).first(pad.axes_length);
      for (const auto& axis : axes) {
        if (fabs(axis) > kAxisMoveAmountThreshold) {
          return true;
        }
      }
    }
  }
  return false;
}

}  // namespace device
