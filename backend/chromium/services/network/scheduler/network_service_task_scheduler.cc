// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/network/scheduler/network_service_task_scheduler.h"

#include "base/feature_list.h"
#include "base/memory/ptr_util.h"
#include "base/task/current_thread.h"
#include "base/task/sequence_manager/sequence_manager_impl.h"
#include "base/task/sequence_manager/task_queue.h"
#include "base/task/single_thread_task_runner.h"
#include "net/base/request_priority.h"
#include "net/base/task/task_runner.h"
#include "services/network/public/cpp/features.h"
#include "services/network/public/cpp/network_service_task_priority.h"
#include "services/network/public/cpp/sequence_manager_configurator.h"

namespace network {

namespace {

// `g_network_service_task_scheduler` is intentionally leaked on shutdown.
NetworkServiceTaskScheduler* g_network_service_task_scheduler = nullptr;

// Network service thread extension of CurrentThread.
class CurrentNetworkServiceThread : public ::base::CurrentThread {
 public:
  static base::sequence_manager::internal::SequenceManagerImpl*
  GetCurrentSequenceManagerImpl() {
    return CurrentThread::GetCurrentSequenceManagerImpl();
  }
};

}  // namespace

// static
void NetworkServiceTaskScheduler::MaybeCreate() {
  if (!IsSequenceManagerConfigured()) {
    return;
  }
  if (g_network_service_task_scheduler) {
    return;
  }
  auto* sequence_manager =
      CurrentNetworkServiceThread::GetCurrentSequenceManagerImpl();
  CHECK_EQ(static_cast<size_t>(sequence_manager->GetPriorityCount()),
           static_cast<size_t>(
               internal::NetworkServiceTaskPriority::kPriorityCount));
  g_network_service_task_scheduler =
      new NetworkServiceTaskScheduler(sequence_manager);
  g_network_service_task_scheduler->SetUpNetTaskRunners();
}

NetworkServiceTaskScheduler::NetworkServiceTaskScheduler(
    base::sequence_manager::SequenceManager* sequence_manager)
    : task_queues_(sequence_manager) {
  // Enable crash keys for the sequence manager to help debug scheduler related
  // crashes.
  sequence_manager->EnableCrashKeys("network_service_scheduler_async_stack");
  // Set the default task runner for the current thread.
  sequence_manager->SetDefaultTaskRunner(GetDefaultTaskRunner());
}

void NetworkServiceTaskScheduler::SetUpNetTaskRunners() {
  net::internal::TaskRunnerGlobals& globals =
      net::internal::GetTaskRunnerGlobals();

  // Unless the feature is enabled, we use two task queues, DEFAULT and
  // HIGHEST.
  static_assert(net::RequestPriority::DEFAULT_PRIORITY <
                net::RequestPriority::HIGHEST);
  for (int i = 0; i < net::NUM_PRIORITIES; ++i) {
    globals.task_runners[i] =
        GetTaskRunner(net::RequestPriority::DEFAULT_PRIORITY);
  }
  // Highest is used only for net::RequestPriority::HIGHEST.
  globals.task_runners[net::RequestPriority::HIGHEST] =
      GetTaskRunner(net::RequestPriority::HIGHEST);
}

const scoped_refptr<base::SingleThreadTaskRunner>&
NetworkServiceTaskScheduler::GetTaskRunner(
    net::RequestPriority priority) const {
  return task_queues_.GetTaskRunner(priority);
}

const scoped_refptr<base::SingleThreadTaskRunner>&
NetworkServiceTaskScheduler::GetDefaultTaskRunner() const {
  return task_queues_.GetDefaultTaskRunner();
}

}  // namespace network
