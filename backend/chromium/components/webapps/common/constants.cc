// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/webapps/common/constants.h"

namespace webapps {

// Maximum dimension can't be more than 2.3 times as long as the minimum
// dimension for screenshots.
const double kMaximumScreenshotRatio = 2.3;

const int kMinimumScreenshotSizeInPx = 320;

const int kMaximumScreenshotSizeInPx = 3840;

const int kMaximumNumOfScreenshots = 8;

}  // namespace webapps
