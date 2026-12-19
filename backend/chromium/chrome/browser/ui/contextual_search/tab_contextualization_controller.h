// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_CONTEXTUAL_SEARCH_TAB_CONTEXTUALIZATION_CONTROLLER_H_
#define CHROME_BROWSER_UI_CONTEXTUAL_SEARCH_TAB_CONTEXTUALIZATION_CONTROLLER_H_

#include <memory>
#include <optional>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "components/lens/contextual_input.h"
#include "components/lens/lens_bitmap_processing.h"
#include "components/tabs/public/tab_interface.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

namespace lens {

// vimbrowser: no page context (optimization guide page content) or tab
// screenshots for contextual search. Kept as an inert stub for its callers.
class TabContextualizationController {
 public:
  explicit TabContextualizationController(tabs::TabInterface* tab);
  virtual ~TabContextualizationController();

  DECLARE_USER_DATA(TabContextualizationController);
  static TabContextualizationController* From(tabs::TabInterface* tab);

  using GetPageContextCallback = base::OnceCallback<void(
      std::unique_ptr<lens::ContextualInputData> page_content_data)>;
  using CaptureScreenshotCallback = base::OnceCallback<void(const SkBitmap&)>;

  // Always false.
  bool GetInitialPageContextEligibility();
  bool GetCurrentPageContextEligibility();

  // Runs `callback` with empty contextual input data.
  virtual void GetPageContext(GetPageContextCallback callback);

  // Runs `callback` with an empty bitmap.
  virtual void CaptureScreenshot(
      std::optional<lens::ImageEncodingOptions> image_options,
      CaptureScreenshotCallback callback);

 private:
  ::ui::ScopedUnownedUserData<TabContextualizationController>
      scoped_unowned_user_data_;
};

}  // namespace lens

#endif  // CHROME_BROWSER_UI_CONTEXTUAL_SEARCH_TAB_CONTEXTUALIZATION_CONTROLLER_H_
