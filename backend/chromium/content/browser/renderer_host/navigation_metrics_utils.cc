// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/renderer_host/navigation_metrics_utils.h"

#include "base/metrics/histogram_macros.h"
#include "content/browser/renderer_host/render_frame_host_impl.h"

namespace content {

void MaybeRecordAdClickMainFrameNavigationMetrics(
    RenderFrameHostImpl* initiator_frame,
    bool started_with_transient_activation,
    bool started_by_ad) {
  if (!initiator_frame) {
    return;
  }

  if (started_with_transient_activation && started_by_ad) {
    UMA_HISTOGRAM_BOOLEAN("Navigation.MainFrame.FromAdClick", true);
  }
}

}  // namespace content
