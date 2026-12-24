/*
 *  Copyright 2004 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef RTC_BASE_THREAD_H_
#define RTC_BASE_THREAD_H_

#include <memory>
#include <type_traits>
#include <utility>

#include "api/function_view.h"
#include "api/location.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "rtc_base/system/rtc_export.h"
#include "rtc_base/thread_annotations.h"

namespace webrtc {

// A thread that WebRTC may post tasks to and make blocking calls on. The
// threads themselves belong to Chromium: components/webrtc/thread_wrapper.h is
// the only implementation, and runs everything on a base task runner.
class RTC_LOCKABLE RTC_EXPORT Thread : public TaskQueueBase {
 public:
  Thread(const Thread&) = delete;
  Thread& operator=(const Thread&) = delete;

  // The Thread of the calling thread, null if it has none.
  static Thread* Current();
  bool IsCurrent() const;

  // Runs a functor on this thread and blocks the calling thread until it is
  // done.
  // Ex: thread.BlockingCall([&] { result = MyFunctionReturningBool(); });
  // NOTE: Blocking calls are DISCOURAGED, consider if what you're doing can
  // be achieved with PostTask() and callbacks instead.
  void BlockingCall(FunctionView<void()> functor,
                    const Location& location = Location::Current()) {
    BlockingCallImpl(std::move(functor), location);
  }

  template <typename Functor,
            typename ReturnT = std::invoke_result_t<Functor>,
            typename = typename std::enable_if_t<!std::is_void_v<ReturnT>>>
  ReturnT BlockingCall(Functor&& functor,
                       const Location& location = Location::Current()) {
    ReturnT result;
    BlockingCall([&] { result = std::forward<Functor>(functor)(); }, location);
    return result;
  }

  // From TaskQueueBase. Threads are not owned by WebRTC, never call this.
  void Delete() override;

 protected:
  Thread();
  ~Thread() override;

  // Makes this the current Thread and task queue of the calling thread, until
  // UnwrapCurrent().
  void WrapCurrent();
  void UnwrapCurrent();

  virtual void BlockingCallImpl(FunctionView<void()> functor,
                                const Location& location) = 0;

 private:
  std::unique_ptr<TaskQueueBase::CurrentTaskQueueSetter>
      task_queue_registration_;
};

}  //  namespace webrtc

#endif  // RTC_BASE_THREAD_H_
