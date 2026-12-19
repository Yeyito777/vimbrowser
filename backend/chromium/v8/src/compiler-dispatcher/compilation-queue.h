// Copyright 2026 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef V8_COMPILER_DISPATCHER_COMPILATION_QUEUE_H_
#define V8_COMPILER_DISPATCHER_COMPILATION_QUEUE_H_

#include <atomic>
#include <memory>
#include <utility>

#include "src/base/logging.h"
#include "src/base/platform/mutex.h"

namespace v8::internal {

// Compilation jobs belong to exactly one queue or executing thread at a time.
// Thread them through the jobs themselves to avoid allocating a list node on
// each transfer between the isolate and a worker.
template <class Job>
class CompilationQueue final {
 public:
  CompilationQueue() = default;
  CompilationQueue(const CompilationQueue&) = delete;
  CompilationQueue& operator=(const CompilationQueue&) = delete;

  ~CompilationQueue() {
    // The dispatcher has already stopped the workers. Release pending jobs
    // iteratively so a long queue cannot overflow the stack.
    while (head_) {
      auto job = std::move(head_);
      head_ = std::move(job->next_in_queue_);
    }
  }

  // A queue belongs to the isolate, while StackGuard interrupts belong to
  // the current thread. Each completed job must request its own installation
  // even if the output queue was non-empty when the isolate changed threads.
  void Enqueue(std::unique_ptr<Job> job) {
    DCHECK_NOT_NULL(job);
    DCHECK_NULL(job->next_in_queue_);
    base::MutexGuard lock(&mutex_);
    *tail_ = std::move(job);
    tail_ = &(*tail_)->next_in_queue_;
    size_.store(size() + 1, std::memory_order_relaxed);
  }

  std::unique_ptr<Job> Dequeue() {
    base::MutexGuard lock(&mutex_);
    if (!head_) return {};
    auto job = std::move(head_);
    head_ = std::move(job->next_in_queue_);
    if (!head_) tail_ = &head_;
    size_.store(size() - 1, std::memory_order_relaxed);
    return job;
  }

  // GetMaxConcurrency is a scheduler callback. It only needs a count and
  // must not take the lock. All writers serialize through the mutex.
  size_t size() const { return size_.load(std::memory_order_relaxed); }

 private:
  base::Mutex mutex_;
  std::unique_ptr<Job> head_;
  std::unique_ptr<Job>* tail_ = &head_;
  std::atomic<size_t> size_{0};
};

}  // namespace v8::internal

#endif  // V8_COMPILER_DISPATCHER_COMPILATION_QUEUE_H_
