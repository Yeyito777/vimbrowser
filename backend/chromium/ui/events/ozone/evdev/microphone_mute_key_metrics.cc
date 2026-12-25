// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/events/ozone/evdev/microphone_mute_key_metrics.h"

#include <linux/input.h>

#include "base/metrics/histogram_functions.h"

namespace ui {

namespace {
// Telephony Device Page (0x0B) Phone Mute (0x2F) is defined in
// https://usb.org/sites/default/files/hut1_5.pdf.
const int kTelephonyDevicePhoneMute = 0x0b002f;
}  // namespace

MicrophoneMuteKeyMetrics::MicrophoneMuteKeyMetrics(
    const InputDevice& input_device,
    const bool has_keyboard)
    : vendor_id_(input_device.vendor_id), has_keyboard_(has_keyboard) {}

}  // namespace ui
