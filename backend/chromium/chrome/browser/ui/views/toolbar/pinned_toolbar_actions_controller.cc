// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_controller.h"

#include "chrome/browser/ui/views/toolbar/pinned_action_toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_container.h"

// vimbrowser: gutted (PinnedToolbarActionsController::PinnedToolbarActionsController is never constructed).

PinnedToolbarActionsController::~PinnedToolbarActionsController() {
  NOTREACHED();
}
void PinnedToolbarActionsController::TearDown() {}

void PinnedToolbarActionsController::ShowActionEphemerallyInToolbar(
    actions::ActionId id,
    bool is_active) {}

bool PinnedToolbarActionsController::IsActionPoppedOut(actions::ActionId id) {
  return {};
}

PinnedActionToolbarButton* PinnedToolbarActionsController::GetButtonFor(
    actions::ActionId id) {
  return {};
}

