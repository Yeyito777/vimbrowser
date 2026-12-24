// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/timing/performance_navigation_timing_activation_start.h"

namespace blink {

// static
DOMHighResTimeStamp PerformanceNavigationTimingActivationStart::activationStart(
    const PerformanceNavigationTiming&) {
  // Set only by the activation of a prerendered page, which never happens here.
  return 0;
}

}  // namespace blink
