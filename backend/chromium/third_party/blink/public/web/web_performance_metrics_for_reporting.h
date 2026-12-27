// Copyright 2010 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_PERFORMANCE_METRICS_FOR_REPORTING_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_PERFORMANCE_METRICS_FOR_REPORTING_H_

#include <optional>

#include "base/time/time.h"
#include "base/unguessable_token.h"
#include "third_party/blink/public/common/performance/largest_contentful_paint_type.h"
#include "third_party/blink/public/platform/web_common.h"
#include "third_party/blink/public/platform/web_private_ptr.h"
#include "third_party/blink/public/platform/web_url_request.h"

namespace blink {

class WindowPerformance;

struct ResourceLoadTimingsForReporting {
  std::optional<base::TimeDelta> discovery_time = std::nullopt;
  std::optional<base::TimeDelta> load_start = std::nullopt;
  std::optional<base::TimeDelta> load_end = std::nullopt;
};

struct LargestContentfulPaintDetailsForReporting {
  double image_paint_time = 0;
  uint64_t image_paint_size = 0;
  ResourceLoadTimingsForReporting resource_load_timings = {};
  blink::LargestContentfulPaintType type =
      blink::LargestContentfulPaintType::kNone;
  double image_bpp = 0.0;
  double text_paint_time = 0;
  uint64_t text_paint_size = 0;
  std::optional<WebURLRequest::Priority> image_request_priority = std::nullopt;
  // The unclamped paint time of the largest content (image/text).
  std::optional<base::TimeTicks> merged_unclamped_paint_time = std::nullopt;
};

// Internal timing data, independent of the web-facing Performance API.
class BLINK_EXPORT WebPerformanceMetricsForReporting {
 public:
  // The count to record the times on requestAnimationFrame after the page is
  // restored from the back-forward cache.
  static constexpr int
      kRequestAnimationFramesToRecordAfterBackForwardCacheRestore = 3;

  ~WebPerformanceMetricsForReporting() { Reset(); }

  WebPerformanceMetricsForReporting() = default;

  WebPerformanceMetricsForReporting(
      const WebPerformanceMetricsForReporting& p) {
    Assign(p);
  }

  WebPerformanceMetricsForReporting& operator=(
      const WebPerformanceMetricsForReporting& p) {
    Assign(p);
    return *this;
  }

  void Reset();
  void Assign(const WebPerformanceMetricsForReporting&);

  // These functions return time in seconds (not milliseconds) since the epoch.
  //
  // TODO (crbug.com/355962211): Update the methods which return double for
  // timing information to return `base::TimeTicks`.
  double NavigationStart() const;
  double ResponseStart() const;
  double DomContentLoadedEventEnd() const;
  double LoadEventEnd() const;
  double FirstPaint() const;
  double FirstContentfulPaint() const;
  LargestContentfulPaintDetailsForReporting LargestContentfulDetailsForMetrics()
      const;
  double FirstInputOrScrollNotifiedTimestamp() const;

#if INSIDE_BLINK
  explicit WebPerformanceMetricsForReporting(WindowPerformance*);
  WebPerformanceMetricsForReporting& operator=(WindowPerformance*);
#endif

 private:
  WebPrivatePtrForGC<WindowPerformance> private_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_PERFORMANCE_METRICS_FOR_REPORTING_H_
