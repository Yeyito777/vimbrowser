// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/shared_highlighting/core/common/shared_highlighting_metrics.h"

#include "base/check_op.h"
#include "base/metrics/histogram_functions.h"

namespace shared_highlighting {

void LogLinkGenerationErrorReason(LinkGenerationError reason) {
  DCHECK_NE(reason, LinkGenerationError::kNone);
  base::UmaHistogramEnumeration("SharedHighlights.LinkGenerated.Error", reason);
}

void LogLinkGenerationStatus(LinkGenerationStatus status) {
  base::UmaHistogramBoolean("SharedHighlights.LinkGenerated",
                            status == LinkGenerationStatus::kSuccess);
}

}  // namespace shared_highlighting
