// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_HISTOGRAM_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_HISTOGRAM_H_

#include <stdint.h>
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/metrics/histogram_base.h"
#include "base/metrics/histogram_macros.h"
#include "base/time/default_tick_clock.h"
#include "base/time/tick_clock.h"
#include "base/time/time.h"
#include "third_party/blink/renderer/platform/platform_export.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"

namespace base {
class HistogramBase;
}

namespace blink {

class PLATFORM_EXPORT CustomCountHistogram {
  USING_FAST_MALLOC(CustomCountHistogram);

 public:
  // Min values should be >=1 as emitted 0s still go into the underflow bucket.
  CustomCountHistogram(const char* name,
                       base::HistogramBase::Sample32 min,
                       base::HistogramBase::Sample32 max,
                       int32_t bucket_count);
  void Count(base::HistogramBase::Sample32);
  void CountMany(base::HistogramBase::Sample32, int count);
  void CountMicroseconds(base::TimeDelta);

 protected:
  explicit CustomCountHistogram(base::HistogramBase*);

  raw_ptr<base::HistogramBase> histogram_;
};

template <typename Derived>
class ScopedUsHistogramTimerBase {
  USING_FAST_MALLOC(ScopedUsHistogramTimerBase);

 public:
  explicit ScopedUsHistogramTimerBase(CustomCountHistogram& counter)
      : ScopedUsHistogramTimerBase(counter,
                                   base::DefaultTickClock::GetInstance()) {}

  ScopedUsHistogramTimerBase(CustomCountHistogram& counter,
                             const base::TickClock* clock)
      : clock_(*clock), start_time_(clock_->NowTicks()), counter_(counter) {}

  ~ScopedUsHistogramTimerBase() {
    if (Derived::ShouldRecord())
      counter_->CountMicroseconds(clock_->NowTicks() - start_time_);
  }

 private:
  const raw_ref<const base::TickClock> clock_;
  base::TimeTicks start_time_;
  const raw_ref<CustomCountHistogram> counter_;
};

class ScopedUsHistogramTimer
    : public ScopedUsHistogramTimerBase<ScopedUsHistogramTimer> {
 public:
  using ScopedUsHistogramTimerBase::ScopedUsHistogramTimerBase;
  static bool ShouldRecord() { return true; }
};

class ScopedHighResUsHistogramTimer
    : public ScopedUsHistogramTimerBase<ScopedHighResUsHistogramTimer> {
 public:
  using ScopedUsHistogramTimerBase::ScopedUsHistogramTimerBase;
  static bool ShouldRecord() { return base::TimeTicks::IsHighResolution(); }
};

static constexpr base::HistogramBase::Sample32 kTimeBasedHistogramMinSample = 1;
static constexpr base::HistogramBase::Sample32 kTimeBasedHistogramMaxSample =
    static_cast<base::Histogram::Sample32>(base::Seconds(10).InMicroseconds());

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_HISTOGRAM_H_
