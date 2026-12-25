// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/download/download_stats.h"

#include "base/metrics/histogram_functions.h"
#include "base/metrics/user_metrics.h"
#include "components/download/public/common/download_content.h"
#include "components/download/public/common/download_stats.h"

void RecordDownloadPathValidation(download::PathValidationResult result,
                                  bool is_transient) {
}
