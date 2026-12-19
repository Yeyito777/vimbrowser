// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/extensions/api/api_browser_context_keyed_service_factories.h"

#include "chrome/browser/extensions/api/tabs/tabs_windows_api.h"
#include "extensions/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "components/safe_browsing/buildflags.h"

#if BUILDFLAG(SAFE_BROWSING_AVAILABLE)
#include "chrome/browser/extensions/api/safe_browsing_private/safe_browsing_private_event_router_factory.h"
#endif  // BUILDFLAG(SAFE_BROWSING_AVAILABLE)
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)

namespace chrome_extensions {

void EnsureApiBrowserContextKeyedServiceFactoriesBuilt() {
  // vimbrowser: only the built-in PDF viewer runs as an extension. Of the
  // Chrome extension API services it needs only TabsWindowsAPI (it dispatches
  // tabs.onZoomChange to the viewer). Bookmarks, commands, notifications,
  // messaging, omnibox, tab capture, webNavigation, bookmark manager,
  // enterprise reporting, networking and side panel services are not
  // registered.
  extensions::TabsWindowsAPI::GetFactoryInstance();
#if BUILDFLAG(ENABLE_EXTENSIONS)
  // TODO(vimbrowser): the services lane removes this with Safe Browsing.
#if BUILDFLAG(SAFE_BROWSING_AVAILABLE)
  extensions::SafeBrowsingPrivateEventRouterFactory::GetInstance();
#endif
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)
}

}  // namespace chrome_extensions
