// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/events/ozone/evdev/input_device_factory_evdev_metrics.h"

#include "base/metrics/histogram_functions.h"

namespace ui {
void InputDeviceFactoryEvdevMetrics::OnDeviceAttach(
    const EventConverterEvdev* converter) {
  std::tuple<bool, std::string, AttachmentForm> vals[] = {
      std::make_tuple(converter->HasMouse(), kMouseAttachmentTypeHistogramName,
                      AttachmentForm::kMouse),
      std::make_tuple(converter->HasPointingStick(),
                      kPointingStickAttachmentTypeHistogramName,
                      AttachmentForm::kPointingStick),
      std::make_tuple(converter->HasTouchpad(),
                      kTouchpadAttachmentTypeHistogramName,
                      AttachmentForm::kTouchpad),
      std::make_tuple(converter->HasTouchscreen(),
                      kTouchscreenAttachmentTypeHistogramName,
                      AttachmentForm::kTouchscreen),
      std::make_tuple(converter->HasPen(), kStylusAttachmentTypeHistogramName,
                      AttachmentForm::kStylus),
      std::make_tuple(converter->HasGamepad(),
                      kGamepadAttachmentTypeHistogramName,
                      AttachmentForm::kGamepad),
      std::make_tuple(converter->HasKeyboard(),
                      kKeyboardAttachmentTypeHistogramName,
                      AttachmentForm::kKeyboard),
  };

  // A converter can be multiple forms, therefore the same converter can
  // generate multiple metric entries.
  for (auto& val : vals) {
    const auto& [has_form, histogram_name, attachment_form] = val;
  }
}

InputDeviceFactoryEvdevMetrics::InputDeviceFactoryEvdevMetrics() = default;

InputDeviceFactoryEvdevMetrics::~InputDeviceFactoryEvdevMetrics() = default;

}  // namespace ui