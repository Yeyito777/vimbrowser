// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_WEBAPPS_COMMON_CONSTANTS_H_
#define COMPONENTS_WEBAPPS_COMMON_CONSTANTS_H_

#include <stddef.h>

namespace webapps {

// Maximum allowed screenshot ratio between the max dimension and min dimension.
extern const double kMaximumScreenshotRatio;

// Minimum dimension size in pixels for screenshots.
extern const int kMinimumScreenshotSizeInPx;

// Maximum dimension size in pixels for screenshots.
extern const int kMaximumScreenshotSizeInPx;

// Maximum number of screenshots allowed, the rest will be ignored.
extern const int kMaximumNumOfScreenshots;

}  // namespace webapps

#endif  // COMPONENTS_WEBAPPS_COMMON_CONSTANTS_H_
