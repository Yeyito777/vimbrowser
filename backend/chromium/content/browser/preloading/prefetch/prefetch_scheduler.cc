// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/preloading/prefetch/prefetch_scheduler.h"

#include "base/auto_reset.h"
#include "base/check_is_test.h"
#include "base/trace_event/trace_event.h"
#include "base/types/pass_key.h"
#include "content/browser/preloading/prefetch/prefetch_container.h"
#include "content/browser/preloading/prefetch/prefetch_document_manager.h"
#include "content/browser/preloading/prefetch/prefetch_features.h"
#include "content/browser/preloading/prefetch/prefetch_request.h"
#include "content/browser/preloading/prefetch/prefetch_service.h"
#include "content/public/common/content_features.h"

namespace content {

namespace {

// The number of prefetches that load at the same time.
constexpr size_t kActiveSetSizeLimit = 1;

bool IsReadyToStartPrefetch(
    const base::WeakPtr<PrefetchContainer>& prefetch_container) {
  // `prefetch_container` must be valid. It will be ensured by `PrefetchService`
  // in the future.
  //
  // Return true and let it handle `PrefetchScheduler::Progress()`.
  //
  // TODO(crbug.com/400761083): Use `CHECK`.
  if (!prefetch_container) {
    return true;
  }

  auto* renderer_initiator_info =
      prefetch_container->request().GetRendererInitiatorInfo();
  if (!renderer_initiator_info) {
    // TODO(crbug.com/40946257): Revisit the resource limits and
    // conditions for starting browser-initiated prefetch.
    return true;
  }

  auto* prefetch_document_manager =
      renderer_initiator_info->prefetch_document_manager();
  // If there is no manager in renderer-initiated prefetch (can happen
  // only in tests), just bypass the check.
  if (!prefetch_document_manager) {
    CHECK_IS_TEST();
    return true;
  }

  // Eviction wil be handled in `PrefetchScheduler::ProgressOne()`.
  return std::get<0>(
      prefetch_document_manager->CanPrefetchNow(prefetch_container.get()));
}

}  // namespace

PrefetchQueue::PrefetchQueue() = default;

PrefetchQueue::~PrefetchQueue() = default;

void PrefetchQueue::Push(base::WeakPtr<PrefetchContainer> prefetch_container) {
  CHECK(prefetch_container);
  // Postcondition: Pushing registered one is not allowed.
  CHECK(!Remove(prefetch_container));

  queue_.push_back(std::move(prefetch_container));
}

bool PrefetchQueue::Remove(
    base::WeakPtr<const PrefetchContainer> prefetch_container) {
  for (auto it = queue_.cbegin(); it != queue_.cend(); ++it) {
    if (it->get() == prefetch_container.get()) {
      queue_.erase(it);
      return true;
    }
  }

  return false;
}

PrefetchScheduler::PrefetchScheduler(PrefetchService* prefetch_service)
    : prefetch_service_(prefetch_service) {}

PrefetchScheduler::~PrefetchScheduler() = default;

bool PrefetchScheduler::IsInActiveSet(
    const PrefetchContainer& prefetch_container) {
  for (auto& active_prefetch_container : active_set_) {
    if (&prefetch_container == active_prefetch_container.get()) {
      return true;
    }
  }

  return false;
}

void PrefetchScheduler::PushAndProgress(PrefetchContainer& prefetch_container) {
  TRACE_EVENT("loading", "PrefetchScheduler::PushAndProgress",
              prefetch_container.request().preload_pipeline_info().GetFlow());

  // Precondition: Pushing already registered one is not allowed.
  for (auto& it : active_set_) {
    if (it.get() == &prefetch_container) {
      NOTREACHED();
    }
  }

  queue_.Push(prefetch_container.GetWeakPtr());

  Progress();
}

void PrefetchScheduler::PushAndProgressAsync(
    PrefetchContainer& prefetch_container) {
  TRACE_EVENT("loading", "PrefetchScheduler::PushAndProgressAsync",
              prefetch_container.request().preload_pipeline_info().GetFlow(),
              perfetto::Flow::FromPointer(this));

  // Precondition: Pushing already registered one is not allowed.
  for (auto& it : active_set_) {
    if (it.get() == &prefetch_container) {
      NOTREACHED();
    }
  }

  queue_.Push(prefetch_container.GetWeakPtr());

  ProgressAsync();
}

void PrefetchScheduler::RemoveAndProgressAsync(
    const PrefetchContainer& prefetch_container,
    bool should_progress) {
  TRACE_EVENT("loading", "PrefetchScheduler::RemoveAndProgressAsync",
              prefetch_container.request().preload_pipeline_info().GetFlow(),
              perfetto::Flow::FromPointer(this));

  [&]() {
    for (auto it = active_set_.cbegin(); it != active_set_.cend(); ++it) {
      if (it->get() == &prefetch_container) {
        active_set_.erase(it);
        return;
      }
    }

    queue_.Remove(prefetch_container.GetWeakPtr());
  }();

  if (!should_progress) {
    return;
  }

  // This method can be called in `PrefetechService::EvictPrefetch()` called in
  // `ProcessOne()`. Don't call `ProcessAsync()` to prevent infinite loop in
  // that case.
  if (!in_eviction_) {
    ProgressAsync();
  }
}

void PrefetchScheduler::ProgressAsync() {
  if (is_progress_scheduled_) {
    return;
  }
  is_progress_scheduled_ = true;

  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PrefetchScheduler::Progress,
                                weak_method_factory_.GetWeakPtr()));
}

void PrefetchScheduler::Progress() {
#if DCHECK_IS_ON()
  // Asserts that reentrancy doesn't happen.
  CHECK(!progress_reentrancy_guard_);
  base::AutoReset guard(&progress_reentrancy_guard_, true);
#endif

  TRACE_EVENT("loading", "PrefetchScheduler::Progress",
              perfetto::TerminatingFlow::FromPointer(this));

  // Note that this doesn't correspond to the update in `ProgressAsync()` in 1:1
  // and there is a case updating `false` to `false` as this method can be
  // called from `PrefetchService` directly.
  is_progress_scheduled_ = false;

  // Execute something that should be done for each start of `Progress()`.
  //
  // TODO(crbug.com/443681583)): Remove it if possible.
  prefetch_service_->PrepareProgress(base::PassKey<PrefetchScheduler>());

  // Start prefetches that can be started, first in first out, until the active
  // set is full or none is left.
  //
  // Invariant: `active_set_.size() == 0 && there is a ready prefetch` is false.
  // I.e. doesn't stuck.
  while (active_set_.size() < kActiveSetSizeLimit) {
    std::optional<base::WeakPtr<PrefetchContainer>> prefetch_container =
        queue_.Pop(IsReadyToStartPrefetch);
    if (!prefetch_container.has_value()) {
      break;
    }

    // It must be valid. It will be ensured by `PrefetchService` in the future.
    //
    // TODO(crbug.com/400761083): Use `CHECK`.
    if (!prefetch_container.value()) {
      continue;
    }

    // This call calls a method of `PrefetchService` and can incur methods of
    // `PrefetchScheduler`. It is safe as we don't hold iterators at this
    // timing.
    ProgressOne(std::move(prefetch_container).value());
  }
}

void PrefetchScheduler::ProgressOne(
    base::WeakPtr<PrefetchContainer> prefetch_container) {
  CHECK(prefetch_container);

  // Evict if needed.
  [&]() {
    auto* renderer_initiator_info =
        prefetch_container->request().GetRendererInitiatorInfo();
    if (!renderer_initiator_info) {
      return;
    }

    auto* prefetch_document_manager =
        renderer_initiator_info->prefetch_document_manager();
    if (!prefetch_document_manager) {
      return;
    }

    base::WeakPtr<PrefetchContainer> prefetch_to_evict = std::get<1>(
        prefetch_document_manager->CanPrefetchNow(prefetch_container.get()));
    if (!prefetch_to_evict) {
      return;
    }

    {
      base::AutoReset<bool> guard{&in_eviction_, true};
      prefetch_service_->EvictPrefetch(base::PassKey<PrefetchScheduler>(),
                                       *prefetch_to_evict);
    }
  }();

  prefetch_service_->StartSinglePrefetch(base::PassKey<PrefetchScheduler>(),
                                         *prefetch_container);
  active_set_.push_back(prefetch_container);
}

}  // namespace content
