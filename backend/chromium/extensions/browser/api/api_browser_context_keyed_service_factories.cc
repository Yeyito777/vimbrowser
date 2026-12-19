// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "extensions/browser/api/api_browser_context_keyed_service_factories.h"

#include "extensions/browser/api/content_settings/content_settings_service.h"

namespace extensions {

void EnsureApiBrowserContextKeyedServiceFactoriesBuilt() {
  // vimbrowser: only the built-in PDF viewer runs as an extension. Of the
  // //extensions API services it needs only contentSettings (pdf/main.ts waits
  // for contentSettings.javascript.get()). Declarative rules, webRequest,
  // management, messaging, runtime events, power, storage, sockets, USB, HID,
  // Bluetooth, audio, feedback and networking services are not registered.
  ContentSettingsService::GetFactoryInstance();
}

}  // namespace extensions
