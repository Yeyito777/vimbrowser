// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/timing/performance_timing_for_reporting.h"

#include "third_party/blink/public/common/performance/largest_contentful_paint_type.h"
#include "third_party/blink/public/web/web_performance_metrics_for_reporting.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/loader/document_load_timing.h"
#include "third_party/blink/renderer/core/loader/document_loader.h"
#include "third_party/blink/renderer/core/paint/timing/lcp_objects.h"
#include "third_party/blink/renderer/core/paint/timing/paint_timing.h"
#include "third_party/blink/renderer/core/paint/timing/paint_timing_detector.h"
#include "third_party/blink/renderer/core/timing/performance.h"
#include "third_party/blink/renderer/platform/loader/fetch/resource_load_timing.h"

namespace blink {
namespace {
std::optional<base::TimeTicks> MergeLargestContentfulPaintValues(
    const LargestContentfulPaintDetails& timing) {
  const uint64_t text_paint_size = timing.largest_text_paint_size;
  const uint64_t image_paint_size = timing.largest_image_paint_size;
  if (text_paint_size == 0 && image_paint_size == 0) {
    return std::nullopt;
  }

  const base::TimeTicks largest_text_paint = timing.largest_text_paint_time;
  const base::TimeTicks largest_image_paint = timing.largest_image_paint_time;

  if (text_paint_size == image_paint_size) {
    return std::min(largest_text_paint, largest_image_paint);
  }
  return text_paint_size > image_paint_size ? largest_text_paint
                                            : largest_image_paint;
}
}  // namespace

static uint64_t ToIntegerMilliseconds(base::TimeDelta duration,
                                      bool cross_origin_isolated_capability) {
  // TODO(npm): add histograms to understand when/why |duration| is sometimes
  // negative.
  // TODO(crbug.com/1063989): stop clamping when it is not needed (i.e. for
  // methods which do not expose the timestamp to a web perf API).
  return static_cast<uint64_t>(Performance::ClampTimeResolution(
      duration, cross_origin_isolated_capability));
}

LargestContentfulPaintDetailsForReporting PerformanceTimingForReporting::
    PopulateLargestContentfulPaintDetailsForReporting(
        const LargestContentfulPaintDetails& timing) const {
  // The largest_image_paint_time and the largest_text_paint_time are converted
  // into seconds.
  double largest_image_paint_time =
      base::Milliseconds(
          MonotonicTimeToIntegerMilliseconds(timing.largest_image_paint_time))
          .InSecondsF();

  double largest_text_paint_time =
      base::Milliseconds(
          MonotonicTimeToIntegerMilliseconds(timing.largest_text_paint_time))
          .InSecondsF();

  ResourceLoadTimingsForReporting resource_load_timings = {
      MonotonicTimeToPseudoWallTime(
          timing.resource_load_timings.discovery_time),
      MonotonicTimeToPseudoWallTime(timing.resource_load_timings.load_start),
      MonotonicTimeToPseudoWallTime(timing.resource_load_timings.load_end)};

  std::optional<base::TimeTicks> merged_unclamped_paint_time =
      MergeLargestContentfulPaintValues(timing);

  return {largest_image_paint_time,
          timing.largest_image_paint_size,
          resource_load_timings,
          timing.largest_contentful_paint_type,

          timing.largest_contentful_paint_image_bpp,
          largest_text_paint_time,
          timing.largest_text_paint_size,

          timing.largest_contentful_paint_image_request_priority,
          merged_unclamped_paint_time};
}

PerformanceTimingForReporting::PerformanceTimingForReporting(
    ExecutionContext* context)
    : ExecutionContextClient(context) {
  cross_origin_isolated_capability_ =
      context && context->CrossOriginIsolatedCapability();
}

base::TimeTicks PerformanceTimingForReporting::NavigationStartAsMonotonicTime()
    const {
  DocumentLoadTiming* timing = GetDocumentLoadTiming();
  if (!timing)
    return base::TimeTicks();

  return timing->NavigationStart();
}

uint64_t PerformanceTimingForReporting::FirstPaintForMetrics() const {
  const PaintTiming* timing = GetPaintTiming();
  if (!timing)
    return 0;

  return MonotonicTimeToIntegerMilliseconds(timing->FirstPaintForMetrics());
}

uint64_t PerformanceTimingForReporting::FirstContentfulPaint() const {
  const PaintTiming* timing = GetPaintTiming();
  if (!timing)
    return 0;

  return MonotonicTimeToIntegerMilliseconds(timing->FirstContentfulPaint());
}

LargestContentfulPaintDetailsForReporting
PerformanceTimingForReporting::LargestContentfulPaintDetailsForMetrics() const {
  PaintTimingDetector* paint_timing_detector = GetPaintTimingDetector();
  if (!paint_timing_detector) {
    return {};
  }

  auto timing =
      paint_timing_detector->LargestContentfulPaintDetailsForMetrics();

  return PopulateLargestContentfulPaintDetailsForReporting(timing);
}

uint64_t PerformanceTimingForReporting::FirstInputOrScrollNotifiedTimestamp()
    const {
  PaintTimingDetector* paint_timing_detector = GetPaintTimingDetector();
  if (!paint_timing_detector)
    return 0;

  return MonotonicTimeToIntegerMilliseconds(
      paint_timing_detector->FirstInputOrScrollNotifiedTimestamp());
}

DocumentLoader* PerformanceTimingForReporting::GetDocumentLoader() const {
  return DomWindow() ? DomWindow()->GetFrame()->Loader().GetDocumentLoader()
                     : nullptr;
}

const PaintTiming* PerformanceTimingForReporting::GetPaintTiming() const {
  if (!DomWindow() || !DomWindow()->document())
    return nullptr;
  return &PaintTiming::From(*DomWindow()->document());
}

DocumentLoadTiming* PerformanceTimingForReporting::GetDocumentLoadTiming()
    const {
  DocumentLoader* loader = GetDocumentLoader();
  if (!loader)
    return nullptr;

  return &loader->GetTiming();
}

PaintTimingDetector* PerformanceTimingForReporting::GetPaintTimingDetector()
    const {
  if (!DomWindow())
    return nullptr;
  return &DomWindow()->GetFrame()->View()->GetPaintTimingDetector();
}

std::optional<base::TimeDelta>
PerformanceTimingForReporting::MonotonicTimeToPseudoWallTime(
    const std::optional<base::TimeTicks>& time) const {
  if (!time.has_value())
    return std::nullopt;

  const DocumentLoadTiming* timing = GetDocumentLoadTiming();
  if (!timing)
    return std::nullopt;

  return timing->MonotonicTimeToPseudoWallTime(*time);
}

uint64_t PerformanceTimingForReporting::MonotonicTimeToIntegerMilliseconds(
    base::TimeTicks time) const {
  const DocumentLoadTiming* timing = GetDocumentLoadTiming();
  if (!timing)
    return 0;

  return ToIntegerMilliseconds(timing->MonotonicTimeToPseudoWallTime(time),
                               cross_origin_isolated_capability_);
}

void PerformanceTimingForReporting::Trace(Visitor* visitor) const {
  ExecutionContextClient::Trace(visitor);
}

}  // namespace blink
