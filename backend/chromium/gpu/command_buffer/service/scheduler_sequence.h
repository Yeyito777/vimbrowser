// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef GPU_COMMAND_BUFFER_SERVICE_SCHEDULER_SEQUENCE_H_
#define GPU_COMMAND_BUFFER_SERVICE_SCHEDULER_SEQUENCE_H_

#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "gpu/command_buffer/common/sync_token.h"
#include "gpu/command_buffer/service/scheduler.h"
#include "gpu/command_buffer/service/sequence_id.h"
#include "gpu/command_buffer/service/task_graph.h"
#include "gpu/gpu_gles2_export.h"

namespace gpu {

// Represents a single task execution sequence of the gpu scheduler. Tasks
// posted to a sequence are run in order. Tasks across sequences should be
// synchronized using sync tokens. Destroying the sequence will drop tasks which
// haven't been executed yet.
class GPU_GLES2_EXPORT SchedulerSequence {
 public:
  SchedulerSequence(Scheduler* scheduler,
                    scoped_refptr<base::SingleThreadTaskRunner> task_runner);

  SchedulerSequence(const SchedulerSequence&) = delete;
  SchedulerSequence& operator=(const SchedulerSequence&) = delete;

  // Note: this drops tasks not executed yet.
  ~SchedulerSequence();

  // Returns identifier used for identifying sync tokens with this sequence,
  // and for scheduling.
  SequenceId GetSequenceId();

  // Schedule a task with provided sync token dependencies and release.
  void ScheduleTask(base::OnceClosure task,
                    std::vector<SyncToken> sync_token_fences,
                    const SyncToken& release);

  // Creates a SyncPointClientState associated with the sequence.
  [[nodiscard]] ScopedSyncPointClientState CreateSyncPointClientState(
      CommandBufferNamespace namespace_id,
      CommandBufferId command_buffer_id);

 private:
  const raw_ptr<Scheduler> scheduler_;
  const SequenceId sequence_id_;
};

}  // namespace gpu

#endif  // GPU_COMMAND_BUFFER_SERVICE_SCHEDULER_SEQUENCE_H_
