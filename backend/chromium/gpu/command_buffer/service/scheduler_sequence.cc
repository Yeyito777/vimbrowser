// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "gpu/command_buffer/service/scheduler_sequence.h"

#include <utility>

namespace gpu {

SchedulerSequence::SchedulerSequence(
    Scheduler* scheduler,
    scoped_refptr<base::SingleThreadTaskRunner> task_runner)
    : scheduler_(scheduler),
      sequence_id_(scheduler->CreateSequence(SchedulingPriority::kHigh,
                                             std::move(task_runner))) {}

SchedulerSequence::~SchedulerSequence() {
  scheduler_->DestroySequence(sequence_id_);
}

SequenceId SchedulerSequence::GetSequenceId() {
  return sequence_id_;
}

void SchedulerSequence::ScheduleTask(base::OnceClosure task,
                                     std::vector<SyncToken> sync_token_fences,
                                     const SyncToken& release) {
  scheduler_->ScheduleTask(Scheduler::Task(
      sequence_id_, std::move(task), std::move(sync_token_fences), release));
}

ScopedSyncPointClientState SchedulerSequence::CreateSyncPointClientState(
    CommandBufferNamespace namespace_id,
    CommandBufferId command_buffer_id) {
  return scheduler_->CreateSyncPointClientState(sequence_id_, namespace_id,
                                                command_buffer_id);
}

}  // namespace gpu
