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
#include "chrome/browser/extensions/menu_manager_factory.h"
#include "chrome/browser/extensions/plugin_manager.h"
#include "extensions/browser/permissions/permissions_updater.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "content/public/common/buildflags.h"
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)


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
  extensions::MenuManagerFactory::GetInstance();
  extensions::PermissionsUpdater::EnsureAssociatedFactoryBuilt();

#if BUILDFLAG(ENABLE_EXTENSIONS)
#if BUILDFLAG(ENABLE_PLUGINS)
  // Registers the PDF viewer's application/pdf handler with the plugin list;
  // without it PDFs are downloaded instead of shown.
  extensions::PluginManager::GetFactoryInstance();
#endif  // BUILDFLAG(ENABLE_PLUGINS)
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)
}

}  // namespace chrome_extensions
