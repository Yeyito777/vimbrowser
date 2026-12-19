// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/frame/immersive_mode_controller.h"

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"

DEFINE_USER_DATA(ImmersiveModeController);

// static
ImmersiveModeController* ImmersiveModeController::From(
    BrowserWindowInterface* browser) {
  return {};
}
// static
const ImmersiveModeController* ImmersiveModeController::From(
    const BrowserWindowInterface* browser) {
  return {};
}

ImmersiveModeController::ImmersiveModeController(
    BrowserWindowInterface* browser)
    : scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {}

ImmersiveModeController::~ImmersiveModeController() {
  NOTREACHED();
}

void ImmersiveModeController::AddObserver(Observer* observer) {}

void ImmersiveModeController::RemoveObserver(Observer* observer) {}

