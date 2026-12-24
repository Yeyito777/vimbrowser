/*
 *  Copyright 2004 The WebRTC Project Authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/thread.h"

#include <memory>

#include "absl/base/attributes.h"
#include "api/task_queue/task_queue_base.h"
#include "rtc_base/checks.h"

namespace webrtc {
namespace {

ABSL_CONST_INIT thread_local Thread* current_thread = nullptr;

}  // namespace

Thread::Thread() = default;
Thread::~Thread() = default;

// static
Thread* Thread::Current() {
  return current_thread;
}

bool Thread::IsCurrent() const {
  return current_thread == this;
}

void Thread::WrapCurrent() {
  RTC_DCHECK(!current_thread);
  task_queue_registration_ =
      std::make_unique<TaskQueueBase::CurrentTaskQueueSetter>(this);
  current_thread = this;
}

void Thread::UnwrapCurrent() {
  RTC_DCHECK(IsCurrent());
  task_queue_registration_.reset();
  current_thread = nullptr;
}

void Thread::Delete() {
  RTC_CHECK_NOTREACHED();
}

}  // namespace webrtc
