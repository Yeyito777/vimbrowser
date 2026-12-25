// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_STARTUP_HELPER_H_
#define CONTENT_BROWSER_STARTUP_HELPER_H_

#include "content/common/content_export.h"

namespace content {

// Installs the FeatureList, unless the embedder has already done it.
void CONTENT_EXPORT SetUpFeatureList();

// Starts the ThreadPool.
void CONTENT_EXPORT StartBrowserThreadPool();

}  // namespace content

#endif  // CONTENT_BROWSER_STARTUP_HELPER_H_
