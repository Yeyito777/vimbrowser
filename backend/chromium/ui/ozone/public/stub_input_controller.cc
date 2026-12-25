// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/ozone/public/stub_input_controller.h"

#include <memory>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/notimplemented.h"
#include "base/time/time.h"
#include "ui/events/devices/stylus_state.h"

namespace ui {

class ScopedDisableInputDevicesImpl : public ScopedDisableInputDevices {
 public:
  explicit ScopedDisableInputDevicesImpl(StubInputController& parent)
      : parent_(parent) {
    parent_->num_scoped_input_devices_disablers_++;
  }

  ~ScopedDisableInputDevicesImpl() override {
    parent_->num_scoped_input_devices_disablers_--;
  }

 private:
  raw_ref<StubInputController> parent_;
};

bool StubInputController::HasMouse() {
  return false;
}
bool StubInputController::HasPointingStick() {
  return false;
}
bool StubInputController::HasTouchpad() {
  return false;
}
bool StubInputController::HasHapticTouchpad() {
  return false;
}
bool StubInputController::IsCapsLockEnabled() {
  return false;
}
void StubInputController::SetCapsLockEnabled(bool enabled) {}
bool StubInputController::IsAutoRepeatEnabled() {
  return true;
}
void StubInputController::SetAutoRepeatEnabled(bool enabled) {}
void StubInputController::SetAutoRepeatRate(const base::TimeDelta& delay,
                                            const base::TimeDelta& interval) {}
void StubInputController::GetAutoRepeatRate(base::TimeDelta* delay,
                                            base::TimeDelta* interval) {}
void StubInputController::SetSlowKeysEnabled(bool enabled) {}
bool StubInputController::IsSlowKeysEnabled() const {
  return false;
}
void StubInputController::SetSlowKeysDelay(base::TimeDelta delay) {}
void StubInputController::SetCurrentLayoutByName(
    const std::string& layout_name,
    base::OnceCallback<void(bool success)> callback) {
  std::move(callback).Run(/*success=*/false);
}
void StubInputController::SetKeyboardKeyBitsMapping(
    base::flat_map<int, std::vector<uint64_t>> key_bits_mapping) {}
std::vector<uint64_t> StubInputController::GetKeyboardKeyBits(int id) {
  return std::vector<uint64_t>();
}
void StubInputController::SetTouchEventLoggingEnabled(bool enabled) {
  NOTIMPLEMENTED_LOG_ONCE();
}
void StubInputController::SetPrimaryButtonRight(std::optional<int> device_id,
                                                bool right) {}
void StubInputController::SetGamepadKeyBitsMapping(
    base::flat_map<int, std::vector<uint64_t>> key_bits_mapping) {}
std::vector<uint64_t> StubInputController::GetGamepadKeyBits(int id) {
  return std::vector<uint64_t>();
}
void StubInputController::GetTouchDeviceStatus(
    GetTouchDeviceStatusReply reply) {
  std::move(reply).Run(std::string());
}
void StubInputController::GetTouchEventLog(const base::FilePath& out_dir,
                                           GetTouchEventLogReply reply) {
  std::move(reply).Run(std::vector<base::FilePath>());
}
void StubInputController::DescribeForLog(DescribeForLogReply reply) const {
  std::move(reply).Run(std::string());
}
void StubInputController::SetTouchscreensEnabled(bool enabled) {}
void StubInputController::GetStylusSwitchState(
    GetStylusSwitchStateReply reply) {
  std::move(reply).Run(ui::StylusState::REMOVED);
}
void StubInputController::GetGesturePropertiesService(
    mojo::PendingReceiver<ui::ozone::mojom::GesturePropertiesService>
        receiver) {}
void StubInputController::PlayVibrationEffect(int id,
                                              uint8_t amplitude,
                                              uint16_t duration_millis) {}
void StubInputController::StopVibration(int id) {}
void StubInputController::PlayHapticTouchpadEffect(
    HapticTouchpadEffect effect_type,
    HapticTouchpadEffectStrength strength) {}
void StubInputController::SetHapticTouchpadEffectForNextButtonRelease(
    HapticTouchpadEffect effect_type,
    HapticTouchpadEffectStrength strength) {}

std::unique_ptr<ScopedDisableInputDevices>
StubInputController::DisableInputDevices() {
  return std::make_unique<ScopedDisableInputDevicesImpl>(*this);
}

void StubInputController::DisableKeyboardImposterCheck() {}

}  // namespace ui
