// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "gpu/command_buffer/service/memory_tracking.h"

#include "gpu/ipc/common/command_buffer_id.h"

namespace gpu {

MemoryTracker::MemoryTracker(CommandBufferId command_buffer_id,
                             uint64_t client_tracing_id)
    : command_buffer_id_(command_buffer_id),
      client_tracing_id_(client_tracing_id) {}

MemoryTracker::MemoryTracker() : command_buffer_id_(0), client_tracing_id_(0) {}

MemoryTracker::~MemoryTracker() {
  DCHECK_EQ(mem_traker_size_, 0u);
}

void MemoryTracker::TrackMemoryAllocatedChange(int64_t delta) {
  base::AutoLock auto_lock(memory_tracker_lock_);
  DCHECK(delta >= 0 || mem_traker_size_ >= static_cast<uint64_t>(-delta));

  mem_traker_size_ += delta;
}

uint64_t MemoryTracker::GetSize() const {
  base::AutoLock auto_lock(memory_tracker_lock_);
  return mem_traker_size_;
}

uint64_t MemoryTracker::ClientTracingId() const {
  return client_tracing_id_;
}

int MemoryTracker::ClientId() const {
  return ChannelIdFromCommandBufferId(command_buffer_id_);
}

uint64_t MemoryTracker::ContextGroupTracingId() const {
  return command_buffer_id_.GetUnsafeValue();
}

//
// MemoryTypeTracker
//
MemoryTypeTracker::MemoryTypeTracker(
    scoped_refptr<MemoryTracker> memory_tracker)
    : memory_tracker_(std::move(memory_tracker)) {}

MemoryTypeTracker::~MemoryTypeTracker() {
  DCHECK_EQ(mem_represented_, 0u);
}

void MemoryTypeTracker::TrackMemAlloc(size_t bytes) {
  base::AutoLock auto_lock(lock_);
  DCHECK(bytes >= 0);
  mem_represented_ += bytes;

  if (memory_tracker_ && bytes) {
    memory_tracker_->TrackMemoryAllocatedChange(bytes);
  }
}

void MemoryTypeTracker::TrackMemFree(size_t bytes) {
  base::AutoLock auto_lock(lock_);
  DCHECK(bytes >= 0 && bytes <= mem_represented_);
  mem_represented_ -= bytes;

  if (memory_tracker_ && bytes) {
    memory_tracker_->TrackMemoryAllocatedChange(-static_cast<int64_t>(bytes));
  }
}

size_t MemoryTypeTracker::GetMemRepresented() const {
  base::AutoLock auto_lock(lock_);
  return mem_represented_;
}

}  // namespace gpu
