// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_POWER_MONITOR_CPU_FREQUENCY_UTILS_H_
#define BASE_POWER_MONITOR_CPU_FREQUENCY_UTILS_H_

#include <optional>

#include "base/base_export.h"
#include "base/time/time.h"
#include "base/values.h"

namespace base {

struct BASE_EXPORT CpuFrequencyInfo {
  // These fields map to fields in the win32 PROCESSOR_POWER_INFORMATION
  // struct. They are currently only implemented on Windows since that's
  // the platform being investigated, but they could be replaced with
  // something more generic/cross-platform as needed.

  // The maximum frequency or the frequency limit of a CPU.
  unsigned long max_mhz;
  unsigned long mhz_limit;

  enum class CoreType {
    kPerformance,
    kBalanced,
    kEfficiency,
  };

  // A best effort guess at whether the associated CPU core is a performance
  // core, an efficiency core, or something in between (balanced).
  CoreType type;

  // The number of CPU cores that are in the C0 state (active).
  size_t num_active_cpus;
};

struct BASE_EXPORT CpuThroughputEstimationResult {
  // The estimated CPU frequency of the current core, in Hz.
  double estimated_frequency;
  // True if the current core is different after the estimation loop than
  // before.
  bool migrated;

  // The wall time and thread time of the CPU estimation task's assembly loop.
  base::TimeDelta wall_time;
  base::TimeDelta thread_time;
};

BASE_EXPORT std::optional<CpuThroughputEstimationResult>
EstimateCpuThroughput();

}  // namespace base

#endif  // BASE_POWER_MONITOR_CPU_FREQUENCY_UTILS_H_
