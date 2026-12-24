// Copyright (c) 2013 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#ifndef CEF_LIBCEF_COMMON_TASK_RUNNER_IMPL_H_
#define CEF_LIBCEF_COMMON_TASK_RUNNER_IMPL_H_
#pragma once

#include "base/task/single_thread_task_runner.h"
#include "cef/include/cef_task.h"

// Finds the task runners of CEF's named threads.
class CefTaskRunnerImpl {
 public:
  CefTaskRunnerImpl() = delete;

  // Returns the task runner associated with |threadId|.
  static scoped_refptr<base::SingleThreadTaskRunner> GetTaskRunner(
      CefThreadId threadId);
  // Returns the current task runner.
  static scoped_refptr<base::SingleThreadTaskRunner> GetCurrentTaskRunner();
};

#endif  // CEF_LIBCEF_COMMON_TASK_RUNNER_IMPL_H_
