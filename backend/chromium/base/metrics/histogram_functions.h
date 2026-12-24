// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_METRICS_HISTOGRAM_FUNCTIONS_H_
#define BASE_METRICS_HISTOGRAM_FUNCTIONS_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>
#include <type_traits>

#include "base/base_export.h"
#include "base/byte_count.h"
#include "base/byte_size.h"
#include "base/check_op.h"
#include "base/metrics/histogram.h"
#include "base/metrics/histogram_base.h"
#include "base/time/time.h"

// vimbrowser: nothing reads or uploads histograms, so recording does nothing.

namespace base {

template <typename T>
  requires(std::is_enum_v<T>)
void UmaHistogramEnumeration(std::string_view, T) {}
template <typename T>
  requires(std::is_enum_v<T>)
void UmaHistogramEnumeration(std::string_view, T, T) {}
inline void UmaHistogramExactLinear(std::string_view, int, int) {}
inline void UmaHistogramBoolean(std::string_view, bool) {}
inline void UmaHistogramPercentage(std::string_view, int) {}
inline void UmaHistogramPercentageObsoleteDoNotUse(std::string_view, int) {}
inline void UmaHistogramCustomCounts(std::string_view, int, int, int, size_t) {}
inline void UmaHistogramCounts100(std::string_view, int) {}
inline void UmaHistogramCounts1000(std::string_view, int) {}
inline void UmaHistogramCounts10000(std::string_view, int) {}
inline void UmaHistogramCounts100000(std::string_view, int) {}
inline void UmaHistogramCounts1M(std::string_view, int) {}
inline void UmaHistogramCounts10M(std::string_view, int) {}
inline void UmaHistogramCustomTimes(std::string_view, TimeDelta, TimeDelta, TimeDelta, size_t) {}
inline void UmaHistogramTimes(std::string_view, TimeDelta) {}
inline void UmaHistogramMediumTimes(std::string_view, TimeDelta) {}
inline void UmaHistogramLongTimes(std::string_view, TimeDelta) {}
inline void UmaHistogramLongTimes100(std::string_view, TimeDelta) {}
inline void UmaHistogramCustomMicrosecondsTimes(std::string_view, TimeDelta, TimeDelta, TimeDelta, size_t) {}
inline void UmaHistogramMicrosecondsTimes(std::string_view, TimeDelta) {}
inline void UmaHistogramMemoryKB(std::string_view, int) {}
inline void UmaHistogramMemoryKB(std::string_view, ByteCount) {}
inline void UmaHistogramMemoryKB(std::string_view, ByteSize) {}
inline void UmaHistogramMemoryMB(std::string_view, int) {}
inline void UmaHistogramMemoryMB(std::string_view, ByteCount) {}
inline void UmaHistogramMemoryMB(std::string_view, ByteSize) {}
inline void UmaHistogramMemoryLargeMB(std::string_view, int) {}
inline void UmaHistogramMemoryLargeMB(std::string_view, ByteCount) {}
inline void UmaHistogramMemoryLargeMB(std::string_view, ByteSize) {}
inline void UmaHistogramSparse(std::string_view, int) {}

class ScopedUmaHistogramTimer {
 public:
  enum class ScopedHistogramTiming {
    kMicrosecondTimes,
    kShortTimes,
    kMediumTimes,
    kLongTimes
  };
  explicit ScopedUmaHistogramTimer(
      std::string_view,
      ScopedHistogramTiming = ScopedHistogramTiming::kShortTimes) {}
  ScopedUmaHistogramTimer(ScopedUmaHistogramTimer&&) {}
  ~ScopedUmaHistogramTimer() {}
};

}  // namespace base

#endif  // BASE_METRICS_HISTOGRAM_FUNCTIONS_H_
