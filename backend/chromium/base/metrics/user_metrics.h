// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_METRICS_USER_METRICS_H_
#define BASE_METRICS_USER_METRICS_H_

#include <string>

#include "base/metrics/user_metrics_action.h"
#include "base/time/time.h"

// vimbrowser: nothing reads or uploads user actions, so recording does nothing.

namespace base {

inline void RecordAction(const UserMetricsAction&) {}
inline void RecordComputedAction(const std::string&) {}
inline void RecordComputedActionAt(const std::string&, TimeTicks) {}
inline void RecordComputedActionSince(const std::string&, TimeDelta) {}

}  // namespace base

#endif  // BASE_METRICS_USER_METRICS_H_
