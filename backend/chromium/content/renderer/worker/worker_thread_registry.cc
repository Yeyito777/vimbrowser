// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/renderer/worker/worker_thread_registry.h"

#include <atomic>
#include <utility>

#include "base/check.h"
#include "base/location.h"
#include "base/memory/ptr_util.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "content/public/renderer/worker_thread.h"

namespace content {

namespace {

struct WorkerThreadData {
  WorkerThreadData() {
    // Worker thread ID starts with 1 (0 is reserved for the main thread).
    static std::atomic_int seq{1};
    thread_id = seq++;
  }

  int thread_id = 0;
};

constinit thread_local WorkerThreadData* worker_data = nullptr;

}  // namespace

// WorkerThread implementation:

int WorkerThread::GetCurrentId() {
  return worker_data ? worker_data->thread_id : 0;
}

// WorkerThreadRegistry implementation:

WorkerThreadRegistry::WorkerThreadRegistry() = default;

int WorkerThreadRegistry::PostTaskToAllThreads(
    const base::RepeatingClosure& closure) {
  base::AutoLock locker(task_runner_map_lock_);
  for (const auto& it : task_runner_map_) {
    it.second->PostTask(FROM_HERE, closure);
  }
  return static_cast<int>(task_runner_map_.size());
}

WorkerThreadRegistry* WorkerThreadRegistry::Instance() {
  static base::NoDestructor<WorkerThreadRegistry> worker_thread_registry;
  return worker_thread_registry.get();
}

WorkerThreadRegistry::~WorkerThreadRegistry() = default;

void WorkerThreadRegistry::DidStartCurrentWorkerThread() {
  DCHECK(!worker_data);
  DCHECK(!base::PlatformThread::CurrentRef().is_null());
  worker_data = new WorkerThreadData();
  base::AutoLock locker_(task_runner_map_lock_);
  task_runner_map_[worker_data->thread_id] =
      base::SingleThreadTaskRunner::GetCurrentDefault().get();
  CHECK(task_runner_map_[worker_data->thread_id]);
}

void WorkerThreadRegistry::WillStopCurrentWorkerThread() {
  DCHECK(worker_data);
  {
    base::AutoLock locker(task_runner_map_lock_);
    task_runner_map_.erase(worker_data->thread_id);
  }
  delete worker_data;
  worker_data = nullptr;
}

}  // namespace content
