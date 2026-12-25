// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_TASK_TASK_FEATURES_H_
#define BASE_TASK_TASK_FEATURES_H_

#include "base/time/time.h"

namespace base {

// The leeway of delayed tasks. Along with DelayPolicy, this affects the time at
// which a delayed task runs.
constexpr TimeDelta kDefaultLeeway = Milliseconds(8);

// We consider that delayed tasks above |kMaxPreciseDelay| never need
// DelayPolicy::kPrecise. The value is slightly above 30Hz timer.
constexpr TimeDelta kMaxPreciseDelay = Milliseconds(36);

}  // namespace base

#endif  // BASE_TASK_TASK_FEATURES_H_
