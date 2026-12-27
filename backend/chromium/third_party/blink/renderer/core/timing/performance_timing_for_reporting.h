// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_TIMING_PERFORMANCE_TIMING_FOR_REPORTING_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_TIMING_PERFORMANCE_TIMING_FOR_REPORTING_H_

#include <optional>

#include "base/time/time.h"
#include "third_party/blink/public/web/web_performance_metrics_for_reporting.h"
#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/execution_context/execution_context_lifecycle_observer.h"
#include "third_party/blink/renderer/core/paint/timing/paint_timing_detector.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"

namespace blink {

class DocumentLoadTiming;
class DocumentLoader;
class PaintTiming;
struct LargestContentfulPaintDetails;

// This class is only used for non-web-exposed reporting purposes (e.g. UKM).
class CORE_EXPORT PerformanceTimingForReporting final
    : public GarbageCollected<PerformanceTimingForReporting>,
      public ExecutionContextClient {
 public:
  explicit PerformanceTimingForReporting(ExecutionContext*);

  // These getters are for non-spec timings and used for metrics reporting
  // purposes. They are not to be exposed to JavaScript.

  // The time immediately after the user agent finishes prompting to unload the
  // previous document, or if there is no previous document, the same value as
  // fetchStart.  Intended to be used for correlation with other events internal
  // to blink.
  base::TimeTicks NavigationStartAsMonotonicTime() const;

  // The time the first paint operation was performed.
  uint64_t FirstPaintForMetrics() const;

  // The time of the first 'contentful' paint. A contentful paint is a paint
  // that includes content of some kind (for example, text or image content).
  uint64_t FirstContentfulPaint() const;

  LargestContentfulPaintDetailsForReporting
  LargestContentfulPaintDetailsForMetrics() const;

  // The time at which we are notified of the first input or scroll event which
  // causes the largest contentful paint algorithm to stop.
  uint64_t FirstInputOrScrollNotifiedTimestamp() const;

  void Trace(Visitor*) const override;

  uint64_t MonotonicTimeToIntegerMilliseconds(base::TimeTicks) const;

  LargestContentfulPaintDetailsForReporting
  PopulateLargestContentfulPaintDetailsForReporting(
      const LargestContentfulPaintDetails& timing) const;

 private:
  const PaintTiming* GetPaintTiming() const;
  PaintTimingDetector* GetPaintTimingDetector() const;
  DocumentLoader* GetDocumentLoader() const;
  DocumentLoadTiming* GetDocumentLoadTiming() const;
  std::optional<base::TimeDelta> MonotonicTimeToPseudoWallTime(
      const std::optional<base::TimeTicks>&) const;

  bool cross_origin_isolated_capability_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_TIMING_PERFORMANCE_TIMING_FOR_REPORTING_H_
