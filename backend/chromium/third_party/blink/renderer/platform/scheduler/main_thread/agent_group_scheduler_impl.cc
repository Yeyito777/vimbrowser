// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/scheduler/main_thread/agent_group_scheduler_impl.h"

#include "base/auto_reset.h"
#include "base/task/single_thread_task_runner.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/scheduler/main_thread/main_thread_scheduler_impl.h"
#include "third_party/blink/renderer/platform/scheduler/main_thread/policy_updater.h"
#include "third_party/blink/renderer/platform/scheduler/public/dummy_schedulers.h"

namespace blink {
namespace scheduler {

// static
std::unique_ptr<WebAgentGroupScheduler>
WebAgentGroupScheduler::CreateForTesting() {
  return std::make_unique<WebAgentGroupScheduler>(
      CreateDummyAgentGroupScheduler());
}

MainThreadTaskQueue::QueueCreationParams DefaultTaskQueueCreationParams(
    AgentGroupSchedulerImpl* agent_group_scheduler_impl) {
  return MainThreadTaskQueue::QueueCreationParams(
             MainThreadTaskQueue::QueueType::kDefault)
      .SetShouldMonitorQuiescence(true)
      .SetAgentGroupScheduler(agent_group_scheduler_impl);
}

MainThreadTaskQueue::QueueCreationParams CompositorTaskRunnerCreationParams(
    AgentGroupSchedulerImpl* agent_group_scheduler_impl) {
  return MainThreadTaskQueue::QueueCreationParams(
             MainThreadTaskQueue::QueueType::kCompositor)
      .SetShouldMonitorQuiescence(true)
      .SetPrioritisationType(
          MainThreadTaskQueue::QueueTraits::PrioritisationType::kCompositor)
      .SetAgentGroupScheduler(agent_group_scheduler_impl);
}

AgentGroupSchedulerImpl::AgentGroupSchedulerImpl(
    MainThreadSchedulerImpl& main_thread_scheduler)
    : default_task_queue_(main_thread_scheduler.NewTaskQueue(
          DefaultTaskQueueCreationParams(this))),
      default_task_runner_(default_task_queue_->CreateTaskRunner(
          TaskType::kMainThreadTaskQueueDefault)),
      compositor_task_queue_(main_thread_scheduler.NewTaskQueue(
          CompositorTaskRunnerCreationParams(this))),
      compositor_task_runner_(compositor_task_queue_->CreateTaskRunner(
          TaskType::kMainThreadTaskQueueCompositor)),
      main_thread_scheduler_(main_thread_scheduler) {
  DCHECK(!default_task_queue_->GetFrameScheduler());
  DCHECK_EQ(default_task_queue_->GetAgentGroupScheduler(), this);
}

AgentGroupSchedulerImpl::~AgentGroupSchedulerImpl() {
  CHECK(page_schedulers_.empty());
}

void AgentGroupSchedulerImpl::Dispose() {
  default_task_queue_->DetachTaskQueue();
  compositor_task_queue_->DetachTaskQueue();
}

std::unique_ptr<PageScheduler> AgentGroupSchedulerImpl::CreatePageScheduler(
    PageScheduler::Delegate* delegate) {
  auto page_scheduler = std::make_unique<PageSchedulerImpl>(delegate, *this);
  main_thread_scheduler_->AddPageScheduler(page_scheduler.get());
  page_schedulers_.insert(page_scheduler.get());
  return page_scheduler;
}

scoped_refptr<base::SingleThreadTaskRunner>
AgentGroupSchedulerImpl::DefaultTaskRunner() {
  return default_task_runner_;
}

scoped_refptr<base::SingleThreadTaskRunner>
AgentGroupSchedulerImpl::CompositorTaskRunner() {
  return compositor_task_runner_;
}

scoped_refptr<MainThreadTaskQueue>
AgentGroupSchedulerImpl::CompositorTaskQueue() {
  return compositor_task_queue_;
}

WebThreadScheduler& AgentGroupSchedulerImpl::GetMainThreadScheduler() {
  return *main_thread_scheduler_;
}

v8::Isolate* AgentGroupSchedulerImpl::Isolate() {
  // TODO(dtapuska): crbug.com/1051790 implement an Isolate per scheduler.
  v8::Isolate* isolate = main_thread_scheduler_->isolate();
  DCHECK(isolate);
  return isolate;
}

void AgentGroupSchedulerImpl::AddAgent(Agent* agent) {
  DCHECK(!agents_.Contains(agent));
  agents_.insert(agent);
}

void AgentGroupSchedulerImpl::PerformMicrotaskCheckpoint() {
  // This runs after every task, and `agents_` holds the agents of past
  // documents until they are garbage collected.
  bool needs_checkpoint = false;
  for (Agent* agent : agents_) {
    if (agent->NeedsMicrotaskCheckpoint()) {
      needs_checkpoint = true;
      break;
    }
  }
  if (!needs_checkpoint) {
    return;
  }

  // This code is performance sensitive so we do not wish to allocate
  // memory, use an inline vector of 10.
  HeapVector<Member<Agent>, 10> agents;
  for (Agent* agent : agents_) {
    agents.push_back(agent);
  }
  for (Agent* agent : agents) {
    DCHECK(agents_.Contains(agent));
    // Asked at its turn: the agents before it may have given it work.
    if (agent->NeedsMicrotaskCheckpoint()) {
      agent->PerformMicrotaskCheckpoint();
    }
  }
}

void AgentGroupSchedulerImpl::Trace(Visitor* visitor) const {
  AgentGroupScheduler::Trace(visitor);
  visitor->Trace(agents_);
}

void AgentGroupSchedulerImpl::AddPageSchedulerForTesting(
    PageSchedulerImpl* page_scheduler) {
  CHECK(!page_schedulers_.Contains(page_scheduler));
  page_schedulers_.insert(page_scheduler);
}

void AgentGroupSchedulerImpl::RemovePageScheduler(
    PageSchedulerImpl* page_scheduler) {
  auto it = page_schedulers_.find(page_scheduler);
  CHECK(it != page_schedulers_.end());
  page_schedulers_.erase(it);
}

void AgentGroupSchedulerImpl::OnUrgentMessageReceived() {
  // TODO(crbug.com/40114705): This forwards to `main_thread_scheduler_`, which
  // will prioritize all default task queues until the urgent messages are
  // handled. It might be better to only prioritize `default_task_queue_`, which
  // depends on MBIMode being non-legacy and MbiOverrideTaskRunnerHandle being
  // enabled (because of crbug.com/40182014).
  main_thread_scheduler_->OnUrgentMessageReceived();
}

void AgentGroupSchedulerImpl::OnUrgentMessageProcessed() {
  main_thread_scheduler_->OnUrgentMessageProcessed();
}

}  // namespace scheduler
}  // namespace blink
