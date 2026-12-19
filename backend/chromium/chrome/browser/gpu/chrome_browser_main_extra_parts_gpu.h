// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_GPU_CHROME_BROWSER_MAIN_EXTRA_PARTS_GPU_H_
#define CHROME_BROWSER_GPU_CHROME_BROWSER_MAIN_EXTRA_PARTS_GPU_H_

#include "chrome/browser/chrome_browser_main_extra_parts.h"

class ChromeBrowserMainExtraPartsGpu : public ChromeBrowserMainExtraParts {
 public:
  ChromeBrowserMainExtraPartsGpu();
  ~ChromeBrowserMainExtraPartsGpu() override;

  ChromeBrowserMainExtraPartsGpu(const ChromeBrowserMainExtraPartsGpu&) =
      delete;
  ChromeBrowserMainExtraPartsGpu& operator=(
      const ChromeBrowserMainExtraPartsGpu&) = delete;

  // ChromeBrowserMainExtraParts:
  void PreCreateThreads() override;
};

#endif  // CHROME_BROWSER_GPU_CHROME_BROWSER_MAIN_EXTRA_PARTS_GPU_H_
