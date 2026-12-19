// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/sessions/session_tab_helper_factory.h"

#include "components/sessions/content/session_tab_helper.h"
#include "extensions/buildflags/buildflags.h"

#if BUILDFLAG(ENABLE_EXTENSIONS_CORE)
#include "extensions/browser/extension_web_contents_observer.h"
#endif

void CreateSessionServiceTabHelper(content::WebContents* contents) {
  if (sessions::SessionTabHelper::FromWebContents(contents))
    return;

  sessions::SessionTabHelper::CreateForWebContents(contents);

#if BUILDFLAG(ENABLE_EXTENSIONS_CORE)
  auto* observer =
      extensions::ExtensionWebContentsObserver::GetForWebContents(contents);

  if (observer) {
    observer->ListenToWindowIdChangesFrom(
        sessions::SessionTabHelper::FromWebContents(contents));
  }
#endif
}
