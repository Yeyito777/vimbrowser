// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "extensions/browser/core_browser_context_keyed_service_factories.h"

#include "components/guest_view/buildflags/buildflags.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/extension_navigation_registry.h"
#include "extensions/browser/extension_prefs_factory.h"
#include "extensions/browser/extension_prefs_helper_factory.h"
#include "extensions/browser/extension_protocols.h"
#include "extensions/browser/extension_registrar_factory.h"
#include "extensions/browser/image_loader_factory.h"
#include "extensions/browser/message_tracker.h"
#include "extensions/browser/permissions_manager.h"
#include "extensions/browser/process_manager_factory.h"
#include "extensions/browser/renderer_startup_helper.h"
#include "extensions/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "extensions/browser/guest_view/mime_handler_view/mime_handler_stream_manager.h"
#endif

namespace extensions {

void EnsureCoreBrowserContextKeyedServiceFactoriesBuilt() {
  // vimbrowser: only component extensions (the PDF viewer) are loaded, so
  // there are no app windows, installers, pending/delayed installs, updates,
  // extension service workers, user script worlds, extension actions or
  // webRequest event routing.
  EnsureExtensionURLLoaderFactoryShutdownNotifierFactoryBuilt();
  EventRouterFactory::GetInstance();
  ExtensionFunction::EnsureShutdownNotifierFactoryBuilt();
  ExtensionPrefsFactory::GetInstance();
  ExtensionNavigationRegistry::GetFactoryInstance();
  ExtensionPrefsHelperFactory::GetInstance();
  ExtensionRegistrarFactory::GetInstance();
  ImageLoaderFactory::GetInstance();
  MessageTracker::GetFactory();
#if BUILDFLAG(ENABLE_EXTENSIONS)
  MimeHandlerStreamManager::EnsureFactoryBuilt();
#endif
  PermissionsManager::GetFactory();
  ProcessManagerFactory::GetInstance();
  RendererStartupHelperFactory::GetInstance();
}

}  // namespace extensions
