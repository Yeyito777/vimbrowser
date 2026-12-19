// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/contextual_search/tab_contextualization_controller.h"

#include <utility>

namespace lens {

DEFINE_USER_DATA(TabContextualizationController);

TabContextualizationController::TabContextualizationController(
    tabs::TabInterface* tab)
    : scoped_unowned_user_data_(tab->GetUnownedUserDataHost(), *this) {}

TabContextualizationController::~TabContextualizationController() = default;

// static
TabContextualizationController* TabContextualizationController::From(
    tabs::TabInterface* tab) {
  return tab ? Get(tab->GetUnownedUserDataHost()) : nullptr;
}

bool TabContextualizationController::GetInitialPageContextEligibility() {
  return false;
}

bool TabContextualizationController::GetCurrentPageContextEligibility() {
  return false;
}

void TabContextualizationController::GetPageContext(
    GetPageContextCallback callback) {
  std::move(callback).Run(std::make_unique<lens::ContextualInputData>());
}

void TabContextualizationController::CaptureScreenshot(
    std::optional<lens::ImageEncodingOptions> image_options,
    CaptureScreenshotCallback callback) {
  std::move(callback).Run(SkBitmap());
}

}  // namespace lens
