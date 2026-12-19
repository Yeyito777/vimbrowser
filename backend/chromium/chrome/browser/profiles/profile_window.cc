// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/profiles/profile_window.h"

#include <utility>

#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_finder.h"
#include "chrome/browser/ui/browser_window.h"

namespace profiles {

void SwitchToProfile(const base::FilePath& path,
                     bool always_create,
                     base::OnceCallback<void(Browser*)> callback) {
  auto* manager = g_browser_process->profile_manager();
  auto* entry =
      manager->GetProfileAttributesStorage().GetProfileAttributesWithPath(path);
  Browser* browser = nullptr;
  if (!always_create && entry && !entry->IsSigninRequired()) {
    if (auto* profile = manager->GetProfileByPath(path)) {
      browser = chrome::FindTabbedBrowser(profile, false);
    }
  }
  if (browser) {
    browser->window()->Activate();
  }
  if (callback) {
    std::move(callback).Run(browser);
  }
}

void CloseProfileWindows(Profile* profile) {
  chrome::CloseAllBrowsersWithProfile(profile, /*skip_beforeunload=*/false);
}

}  // namespace profiles
