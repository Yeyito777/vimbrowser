// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/sharesheet/share_action/share_action.h"

namespace sharesheet {

bool ShareAction::HasActionView() {
  return false;
}

bool ShareAction::ShouldShowAction(const apps::IntentPtr& intent,
                                   bool contains_hosted_document) {
  return !contains_hosted_document;
}

bool ShareAction::OnAcceleratorPressed(const ui::Accelerator& accelerator) {
  return false;
}

void ShareAction::SetActionCleanupCallbackForArc(
    base::OnceCallback<void()> callback) {
  return;
}

}  // namespace sharesheet
