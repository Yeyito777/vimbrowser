// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/preloading/prefetch/prefetch_features.h"

#include "content/public/browser/content_browser_client.h"
#include "content/public/common/content_client.h"

namespace features {

bool IsPrefetchServiceWorkerEnabled(content::BrowserContext* browser_context) {
  return content::GetContentClient()
      ->browser()
      ->IsPrefetchWithServiceWorkerAllowed(browser_context);
}

}  // namespace features
