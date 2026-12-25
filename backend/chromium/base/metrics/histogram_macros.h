// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_METRICS_HISTOGRAM_MACROS_H_
#define BASE_METRICS_HISTOGRAM_MACROS_H_

#include "base/check_op.h"
#include "base/metrics/histogram.h"
#include "base/metrics/histogram_macros_internal.h"
#include "base/metrics/histogram_macros_local.h"
#include "base/time/time.h"

// vimbrowser: nothing reads or uploads histograms, so recording does nothing.

#define UMA_HISTOGRAM_ENUMERATION(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_SCALED_ENUMERATION(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_BOOLEAN(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_EXACT_LINEAR(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_PERCENTAGE(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_SCALED_EXACT_LINEAR(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_COUNTS_100(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_COUNTS_1000(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_COUNTS_10000(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_COUNTS_100000(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_COUNTS_1M(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_COUNTS_10M(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_CUSTOM_COUNTS(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_MEDIUM_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_LONG_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_LONG_TIMES_100(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_CUSTOM_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_CUSTOM_MICROSECONDS_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_MEMORY_KB(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_MEMORY_MEDIUM_MB(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_MEMORY_LARGE_MB(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_STABILITY_HISTOGRAM_BOOLEAN(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_STABILITY_HISTOGRAM_COUNTS_100(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_STABILITY_HISTOGRAM_CUSTOM_COUNTS(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_STABILITY_HISTOGRAM_ENUMERATION(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_STABILITY_HISTOGRAM_LONG_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_STABILITY_HISTOGRAM_PERCENTAGE(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_SPARSE(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_COUNTS(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_MEMORY_MB(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_CUSTOM_ENUMERATION(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define DEPRECATED_UMA_HISTOGRAM_MEDIUM_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define UMA_HISTOGRAM_SPLIT_BY_PROCESS_PRIORITY(macro, time, interval, name, ...) \
  ::base::internal::IgnoreSample(time, interval, name, __VA_ARGS__)
#define SCOPED_UMA_HISTOGRAM_TIMER(name) static_cast<void>(0)
#define SCOPED_UMA_HISTOGRAM_LONG_TIMER(name) static_cast<void>(0)
#define SCOPED_UMA_HISTOGRAM_TIMER_MICROS(name) static_cast<void>(0)
#define SCOPED_UMA_HISTOGRAM_TIMER_MICROS_SUBSAMPLED(name, should_sample) \
  ::base::internal::IgnoreSample(should_sample)

#endif  // BASE_METRICS_HISTOGRAM_MACROS_H_
