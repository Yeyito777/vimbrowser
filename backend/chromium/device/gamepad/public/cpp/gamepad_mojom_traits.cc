// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "device/gamepad/public/cpp/gamepad_mojom_traits.h"

#include <cstdint>

#include "base/compiler_specific.h"
#include "base/containers/span.h"

namespace mojo {

// static
bool StructTraits<device::mojom::GamepadButtonDataView, device::GamepadButton>::
    Read(device::mojom::GamepadButtonDataView data,
         device::GamepadButton* out) {
  out->pressed = data.pressed();
  out->touched = data.touched();
  out->value = data.value();
  return true;
}

// static
device::mojom::GamepadHapticActuatorType
EnumTraits<device::mojom::GamepadHapticActuatorType,
           device::GamepadHapticActuatorType>::
    ToMojom(device::GamepadHapticActuatorType input) {
  switch (input) {
    case device::GamepadHapticActuatorType::kVibration:
      return device::mojom::GamepadHapticActuatorType::
          GamepadHapticActuatorTypeVibration;
    case device::GamepadHapticActuatorType::kDualRumble:
      return device::mojom::GamepadHapticActuatorType::
          GamepadHapticActuatorTypeDualRumble;
    case device::GamepadHapticActuatorType::kTriggerRumble:
      return device::mojom::GamepadHapticActuatorType::
          GamepadHapticActuatorTypeTriggerRumble;
  }

  NOTREACHED();
}

// static
bool EnumTraits<device::mojom::GamepadHapticActuatorType,
                device::GamepadHapticActuatorType>::
    FromMojom(device::mojom::GamepadHapticActuatorType input,
              device::GamepadHapticActuatorType* output) {
  switch (input) {
    case device::mojom::GamepadHapticActuatorType::
        GamepadHapticActuatorTypeVibration:
      *output = device::GamepadHapticActuatorType::kVibration;
      return true;
    case device::mojom::GamepadHapticActuatorType::
        GamepadHapticActuatorTypeDualRumble:
      *output = device::GamepadHapticActuatorType::kDualRumble;
      return true;
    case device::mojom::GamepadHapticActuatorType::
        GamepadHapticActuatorTypeTriggerRumble:
      *output = device::GamepadHapticActuatorType::kTriggerRumble;
      return true;
  }

  NOTREACHED();
}

// static
void StructTraits<device::mojom::GamepadHapticActuatorDataView,
                  device::GamepadHapticActuator>::
    SetToNull(device::GamepadHapticActuator* out) {
  *out = {};
  out->not_null = false;
}

// static
bool StructTraits<device::mojom::GamepadHapticActuatorDataView,
                  device::GamepadHapticActuator>::
    Read(device::mojom::GamepadHapticActuatorDataView data,
         device::GamepadHapticActuator* out) {
  out->not_null = true;
  if (!data.ReadType(&out->type))
    return false;
  return true;
}

// static
device::mojom::GamepadMapping
EnumTraits<device::mojom::GamepadMapping, device::GamepadMapping>::ToMojom(
    device::GamepadMapping input) {
  switch (input) {
    case device::GamepadMapping::kNone:
      return device::mojom::GamepadMapping::GamepadMappingNone;
    case device::GamepadMapping::kStandard:
      return device::mojom::GamepadMapping::GamepadMappingStandard;
  }

  NOTREACHED();
}

// static
bool EnumTraits<device::mojom::GamepadMapping, device::GamepadMapping>::
    FromMojom(device::mojom::GamepadMapping input,
              device::GamepadMapping* output) {
  switch (input) {
    case device::mojom::GamepadMapping::GamepadMappingNone:
      *output = device::GamepadMapping::kNone;
      return true;
    case device::mojom::GamepadMapping::GamepadMappingStandard:
      *output = device::GamepadMapping::kStandard;
      return true;
  }

  NOTREACHED();
}

// static
base::span<const uint16_t>
StructTraits<device::mojom::GamepadDataView, device::Gamepad>::id(
    const device::Gamepad& r) {
  size_t id_length = 0;
  while (id_length < device::Gamepad::kIdLengthCap && r.id[id_length] != 0) {
    id_length++;
  }
  return base::span(r.id).first(id_length);
}

// static
bool StructTraits<device::mojom::GamepadDataView, device::Gamepad>::Read(
    device::mojom::GamepadDataView data,
    device::Gamepad* out) {
  out->connected = data.connected();

  base::span<uint16_t> id(out->id);
  if (!data.ReadId(&id)) {
    return false;
  }

  out->timestamp = data.timestamp();

  base::span<double> axes(out->axes);
  if (!data.ReadAxes(&axes)) {
    return false;
  }
  out->axes_length = axes.size();

  std::vector<device::GamepadButton> buttons_vector;
  if (!data.ReadButtons(&buttons_vector)) {
    return false;
  }
  out->buttons_length = buttons_vector.size();
  base::span(out->buttons)
      .first(buttons_vector.size())
      .copy_from(buttons_vector);

  if (!data.ReadVibrationActuator(&out->vibration_actuator))
    return false;

  if (!data.ReadMapping(&out->mapping)) {
    return false;
  }

  return true;
}

}  // namespace mojo
