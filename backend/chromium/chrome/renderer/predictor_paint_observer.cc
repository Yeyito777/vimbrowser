// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/renderer/predictor_paint_observer.h"

#include <algorithm>
#include <utility>

#include "base/time/time.h"
#include "content/public/renderer/render_frame.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/common/loader/lcp_critical_path_predictor_util.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_performance_metrics_for_reporting.h"

PredictorPaintObserver::PredictorPaintObserver(content::RenderFrame* frame)
    : content::RenderFrameObserver(frame) {}

void PredictorPaintObserver::OnDestruct() {
  delete this;
}

void PredictorPaintObserver::DidCommitProvisionalLoad(ui::PageTransition) {
  last_ = chrome::mojom::PredictorPaintTiming();
  committed_ = true;
  DidChangePerformanceTiming();
}

void PredictorPaintObserver::WillDetach(blink::DetachReason) {
  committed_ = false;
  remote_.reset();
}

void PredictorPaintObserver::DidChangePerformanceTiming() {
  if (!committed_ || !render_frame() || !render_frame()->GetWebFrame()) {
    return;
  }
  const auto& perf =
      render_frame()->GetWebFrame()->PerformanceMetricsForReporting();
  const double start = perf.NavigationStart();
  if (start <= 0) {
    return;
  }
  auto relative = [start](double event) {
    return base::Time::FromSecondsSinceUnixEpoch(std::max(event, start)) -
           base::Time::FromSecondsSinceUnixEpoch(start);
  };

  chrome::mojom::PredictorPaintTiming timing;
  if (double fcp = perf.FirstContentfulPaint(); fcp > 0) {
    timing.first_contentful = relative(fcp);
  }
  if (render_frame()->IsMainFrame()) {
    if (double fmp = perf.FirstMeaningfulPaint(); fmp > 0) {
      timing.first_meaningful = relative(fmp);
    }
    timing.activation = perf.PrerenderActivationStart();
  }
  if (blink::LcppEnabled()) {
    if (double input = perf.FirstInputOrScrollNotifiedTimestamp(); input > 0) {
      timing.first_input_or_scroll = relative(input);
    }
    const auto& lcp = perf.LargestContentfulDetailsForMetrics();
    timing.image_size = lcp.image_paint_size;
    timing.text_size = lcp.text_paint_size;
    if (timing.image_size && lcp.image_paint_time > 0) {
      timing.largest_image = relative(lcp.image_paint_time);
    }
    if (timing.text_size) {
      timing.largest_text = relative(lcp.text_paint_time);
    }
  }
  if (last_.Equals(timing)) {
    return;
  }
  if (!remote_) {
    render_frame()->GetRemoteAssociatedInterfaces()->GetInterface(&remote_);
  }
  last_ = std::move(timing);
  remote_->Update(last_.Clone());
}
