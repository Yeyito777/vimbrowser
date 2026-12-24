// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_LOADER_RESOURCE_INITIATOR_HELPER_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_LOADER_RESOURCE_INITIATOR_HELPER_H_

#include "third_party/blink/renderer/core/timing/resource_timing_context.h"
#include "third_party/blink/renderer/platform/scheduler/public/task_attribution_info.h"
#include "third_party/blink/renderer/platform/scheduler/public/task_attribution_tracker.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "v8/include/v8-isolate.h"

namespace blink {

class ResourceInitiatorHelper final {
  STATIC_ONLY(ResourceInitiatorHelper);

 public:

  // When the running JavaScript code is not task-attributable, a nullptr
  // is returned.
  static ResourceTimingContext* GetResourceTimingContext(v8::Isolate& isolate) {
    auto* tracker = scheduler::TaskAttributionTracker::From(&isolate);
    scheduler::TaskAttributionInfo* task_state =
        tracker ? tracker->CurrentTaskState() : nullptr;
    return task_state ? task_state->GetResourceTimingContext() : nullptr;
  }

};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_LOADER_RESOURCE_INITIATOR_HELPER_H_
