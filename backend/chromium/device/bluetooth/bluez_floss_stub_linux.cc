// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: use_bluez=false builds (Web Bluetooth removed). Chrome's Linux
// browser layer still initializes and shuts down BlueZ and records which
// Bluetooth stack is in use. Make those calls no-ops so it links without the
// BlueZ/Floss implementation; the platform adapter is bluetooth_adapter_stub.

#include "device/bluetooth/dbus/bluez_dbus_manager.h"
#include "device/bluetooth/floss/floss_features.h"

namespace bluez {

// static
void BluezDBusManager::Initialize(dbus::Bus* system_bus) {}

// static
void BluezDBusManager::Shutdown() {}

}  // namespace bluez

namespace floss::features {

bool IsFlossEnabled() {
  return false;
}

}  // namespace floss::features
