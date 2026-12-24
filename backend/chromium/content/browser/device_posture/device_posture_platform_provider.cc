// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/device_posture/device_posture_platform_provider.h"

#include "build/build_config.h"
#include "content/browser/device_posture/device_posture_platform_provider_default.h"


namespace content {

// static
std::unique_ptr<DevicePosturePlatformProvider>
DevicePosturePlatformProvider::Create(WebContents* web_contents) {
  return std::make_unique<DevicePosturePlatformProviderDefault>();
}

DevicePosturePlatformProvider::DevicePosturePlatformProvider() = default;

DevicePosturePlatformProvider::~DevicePosturePlatformProvider() = default;

blink::mojom::DevicePostureType
DevicePosturePlatformProvider::GetDevicePosture() {
  return current_posture_;
}

void DevicePosturePlatformProvider::AddObserver(Observer* observer) {
  if (observers_.empty()) {
    StartListening();
  }
  observers_.AddObserver(observer);
}
void DevicePosturePlatformProvider::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
  if (observers_.empty()) {
    StopListening();
  }
}

}  // namespace content
