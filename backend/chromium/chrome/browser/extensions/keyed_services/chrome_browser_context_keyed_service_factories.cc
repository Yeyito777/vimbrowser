// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/extensions/keyed_services/chrome_browser_context_keyed_service_factories.h"

#include "base/trace_event/trace_event.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/chrome_app_icon_service_factory.h"
#include "chrome/browser/extensions/chrome_extension_cookies_factory.h"
#include "chrome/browser/extensions/chrome_extension_system_factory.h"
#include "chrome/browser/extensions/component_loader_factory.h"
#include "chrome/browser/extensions/extension_action_dispatcher.h"
#include "chrome/browser/extensions/extension_management.h"
#include "extensions/browser/permissions/permissions_updater.h"

namespace chrome_extensions {

void EnsureChromeBrowserContextKeyedServiceFactoriesBuilt() {
  // vimbrowser: factories of extension APIs and features vimbrowser does
  // not have (no user-installed extensions; only the PDF viewer runs) are
  // not registered, and their implementations are not built.
  TRACE_EVENT("browser",
              "chrome_extensions::"
              "EnsureChromeBrowserContextKeyedServiceFactoriesBuilt");
  extensions::ChromeAppIconServiceFactory::GetInstance();
  extensions::ChromeExtensionCookiesFactory::GetInstance();
  extensions::ChromeExtensionSystemFactory::GetInstance();
  extensions::ComponentLoaderFactory::GetInstance();
  extensions::ExtensionActionDispatcher::GetFactoryInstance();
  extensions::ExtensionManagementFactory::GetInstance();
  extensions::PermissionsUpdater::EnsureAssociatedFactoryBuilt();

}

}  // namespace chrome_extensions
