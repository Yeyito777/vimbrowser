// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/modules/gamepad/gamepad_comparisons.h"

#include "third_party/blink/renderer/modules/gamepad/gamepad.h"

namespace blink {

namespace {

// A button press must have a value at least this large to qualify as a user
// activation. The selected value should be greater than 0.5 so that axes
// incorrectly mapped as triggers do not generate activations in the idle
// position.
const double kButtonActivationThreshold = 0.9;

}  // namespace

// static
bool GamepadComparisons::HasUserActivation(
    const HeapVector<Member<Gamepad>>& gamepads) {
  // A button press counts as a user activation if the button's value is greater
  // than the activation threshold. A threshold is used so that analog buttons
  // or triggers do not generate an activation from a light touch.
  for (Gamepad* pad : gamepads) {
    if (pad) {
      for (auto button : pad->buttons()) {
        if (button->value() > kButtonActivationThreshold)
          return true;
      }
    }
  }
  return false;
}

// static
void GamepadComparisons::HasGamepadConnectionChanged(bool old_connected,
                                                     bool new_connected,
                                                     bool id_changed,
                                                     bool* gamepad_found,
                                                     bool* gamepad_lost) {
  if (gamepad_found)
    *gamepad_found = id_changed || (!old_connected && new_connected);
  if (gamepad_lost)
    *gamepad_lost = id_changed || (old_connected && !new_connected);
}

GamepadStateCompareResult::GamepadStateCompareResult(
    const HeapVector<Member<Gamepad>>& old_gamepads,
    const HeapVector<Member<Gamepad>>& new_gamepads) {
  any_change_ = CompareGamepads(old_gamepads, new_gamepads);
}

bool GamepadStateCompareResult::IsDifferent() const {
  return any_change_;
}

bool GamepadStateCompareResult::IsGamepadConnected(size_t pad_index) const {
  DCHECK_LT(pad_index, device::Gamepads::kItemsLengthCap);
  return gamepad_connected_.test(pad_index);
}

bool GamepadStateCompareResult::IsGamepadDisconnected(size_t pad_index) const {
  DCHECK_LT(pad_index, device::Gamepads::kItemsLengthCap);
  return gamepad_disconnected_.test(pad_index);
}

bool GamepadStateCompareResult::CompareGamepads(
    const HeapVector<Member<Gamepad>>& old_gamepads,
    const HeapVector<Member<Gamepad>>& new_gamepads) {
  bool any_change = false;
  for (uint32_t i = 0; i < new_gamepads.size(); ++i) {
    Gamepad* old_gamepad = i < old_gamepads.size() ? old_gamepads[i] : nullptr;
    Gamepad* new_gamepad = new_gamepads[i];
    // Check whether the gamepad is newly connected or disconnected.
    bool newly_connected = false;
    bool newly_disconnected = false;
    bool old_connected = old_gamepad && old_gamepad->connected();
    bool new_connected = new_gamepad && new_gamepad->connected();
    if (old_gamepad && new_gamepad) {
      GamepadComparisons::HasGamepadConnectionChanged(
          old_connected, new_connected, old_gamepad->id() != new_gamepad->id(),
          &newly_connected, &newly_disconnected);
    } else {
      newly_connected = new_connected;
      newly_disconnected = old_connected;
    }

    bool any_axis_updated = CompareAxes(old_gamepad, new_gamepad);
    bool any_button_updated = CompareButtons(old_gamepad, new_gamepad);

    if (newly_connected)
      gamepad_connected_.set(i);
    if (newly_disconnected)
      gamepad_disconnected_.set(i);
    if (newly_connected || newly_disconnected || any_axis_updated ||
        any_button_updated) {
      any_change = true;
    }
  }
  return any_change;
}

bool GamepadStateCompareResult::CompareAxes(Gamepad* old_gamepad,
                                            Gamepad* new_gamepad) {
  if (!new_gamepad)
    return false;
  const auto& new_axes = new_gamepad->axes();
  const auto* old_axes = old_gamepad ? &old_gamepad->axes() : nullptr;
  for (wtf_size_t i = 0; i < new_axes.size(); ++i) {
    double old_value = old_axes && i < old_axes->size() ? old_axes->at(i) : 0.0;
    if (old_value != new_axes[i])
      return true;
  }
  return false;
}

bool GamepadStateCompareResult::CompareButtons(Gamepad* old_gamepad,
                                               Gamepad* new_gamepad) {
  if (!new_gamepad)
    return false;
  const auto& new_buttons = new_gamepad->buttons();
  const auto* old_buttons = old_gamepad ? &old_gamepad->buttons() : nullptr;
  for (wtf_size_t i = 0; i < new_buttons.size(); ++i) {
    double new_value = new_buttons[i]->value();
    bool new_pressed = new_buttons[i]->pressed();
    if (old_buttons && i < old_buttons->size()) {
      if (old_buttons->at(i)->value() != new_value ||
          old_buttons->at(i)->pressed() != new_pressed) {
        return true;
      }
    } else if (new_value > 0.0 || new_pressed) {
      return true;
    }
  }
  return false;
}

GamepadStateCompareResult GamepadComparisons::Compare(
    const HeapVector<Member<Gamepad>>& old_gamepads,
    const HeapVector<Member<Gamepad>>& new_gamepads) {
  return GamepadStateCompareResult(old_gamepads, new_gamepads);
}

}  // namespace blink
