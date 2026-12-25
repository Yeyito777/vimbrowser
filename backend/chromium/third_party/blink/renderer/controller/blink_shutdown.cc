// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/public/web/blink.h"

#include "third_party/blink/renderer/platform/scheduler/public/main_thread.h"
#include "third_party/blink/renderer/platform/scheduler/public/main_thread_scheduler.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"
#include "v8/include/v8-isolate.h"

namespace blink {

// Function defined in third_party/blink/public/web/blink.h.
void LogStatsDuringShutdown() {
  // WARNING: this code path is *not* hit during fast shutdown.

  // Give the V8 isolate a chance to dump internal stats useful for performance
  // evaluation and debugging.
  Thread::MainThread()
      ->Scheduler()
      ->ToMainThreadScheduler()
      ->ForEachMainThreadIsolate([&](v8::Isolate* isolate) {
        isolate->DumpAndResetStats();
      });
}

}  // namespace blink
