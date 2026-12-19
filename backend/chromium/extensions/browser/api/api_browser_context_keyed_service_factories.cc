// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "extensions/browser/api/api_browser_context_keyed_service_factories.h"

#include "extensions/browser/api/content_settings/content_settings_service.h"

namespace extensions {

void EnsureApiBrowserContextKeyedServiceFactoriesBuilt() {
  // The profile settings map still depends on this provider.
  ContentSettingsService::GetFactoryInstance();
}

}  // namespace extensions
