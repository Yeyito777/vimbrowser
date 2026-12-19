// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/browser_window/public/browser_window_features.h"

#include "base/notreached.h"

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// vimbrowser: gutted (BrowserWindowFeatures is never constructed).
BrowserWindowFeatures::~BrowserWindowFeatures() {
  NOTREACHED();
}

// static
bool BrowserWindowFeatures::IsNormalBrowser(const Browser* browser) {
  return {};
}

void BrowserWindowFeatures::Init(BrowserWindowInterface* browser) {}

void BrowserWindowFeatures::InitPostWindowConstruction(Browser* browser) {}

void BrowserWindowFeatures::InitPostBrowserViewConstruction(
    BrowserView* browser_view) {}

void BrowserWindowFeatures::InitPostTabModelConstruction(
    BrowserWindowInterface* interface) {}

void BrowserWindowFeatures::OnWebContentsCreated(
    BrowserWindowInterface* interface,
    content::WebContents* target_contents) {}

void BrowserWindowFeatures::TearDownPreBrowserWindowDestruction() {}

SidePanelUI* BrowserWindowFeatures::side_panel_ui() {
  return {};
}

ToastController* BrowserWindowFeatures::toast_controller() {
  return {};
}

LocationBar* BrowserWindowFeatures::location_bar() {
  return {};
}

const LocationBar* BrowserWindowFeatures::location_bar() const {
  return {};
}

FindBarController* BrowserWindowFeatures::GetFindBarController() {
  return {};
}

bool BrowserWindowFeatures::HasFindBarController() const {
  return {};
}

// static
ui::UserDataFactoryWithOwner<BrowserWindowInterface>&
BrowserWindowFeatures::GetUserDataFactoryForTesting() {
  NOTREACHED();
}

// static
ui::UserDataFactoryWithOwner<BrowserWindowInterface>&
BrowserWindowFeatures::GetUserDataFactory() {
  NOTREACHED();
}

