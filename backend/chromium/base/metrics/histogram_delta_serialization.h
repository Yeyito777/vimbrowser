// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_METRICS_HISTOGRAM_DELTA_SERIALIZATION_H_
#define BASE_METRICS_HISTOGRAM_DELTA_SERIALIZATION_H_

#include <string>
#include <vector>

#include "base/base_export.h"

namespace base {

// Snapshots the process-local samples added since the preceding snapshot.
// Each returned byte string describes one histogram and its sample delta.
BASE_EXPORT std::vector<std::string> SerializeHistogramDeltas();

// Merge validated deltas from a child into this process's local diagnostics.
BASE_EXPORT void MergeHistogramDeltas(const std::vector<std::string>& deltas);

}  // namespace base

#endif  // BASE_METRICS_HISTOGRAM_DELTA_SERIALIZATION_H_
