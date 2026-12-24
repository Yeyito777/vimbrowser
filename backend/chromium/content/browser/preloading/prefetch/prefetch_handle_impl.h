// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_PRELOADING_PREFETCH_PREFETCH_HANDLE_IMPL_H_
#define CONTENT_BROWSER_PRELOADING_PREFETCH_PREFETCH_HANDLE_IMPL_H_

#include <optional>

#include "base/memory/weak_ptr.h"

namespace content {

class PrefetchContainer;
class PrefetchService;
enum class PrefetchStatus;

// Controls the prefetch resources associated with this. When the handle is
// destructed, it notifies `PrefetchService` that the corresponding
// `PrefetchContainer` is no longer needed. `PrefetchService` will try to
// release relevant resources by its own decision with best-effort.
class PrefetchHandleImpl final {
 public:
  PrefetchHandleImpl(base::WeakPtr<PrefetchService> prefetch_service,
                     base::WeakPtr<PrefetchContainer> prefetch_container);
  ~PrefetchHandleImpl();

  PrefetchHandleImpl(const PrefetchHandleImpl&) = delete;
  PrefetchHandleImpl& operator=(const PrefetchHandleImpl&) = delete;

  // Returns true if the underlying `PrefetchContainer` is alive.
  bool IsAlive() const;

  // Sets the `PrefetchStatus` that will be set to the `PrefetchContainer` when
  // this handle is destroyed and the `PrefetchContainer`'s `LoadState` is
  // `kStarted` at that time.
  void SetPrefetchStatusOnReleaseStartedPrefetch(
      PrefetchStatus prefetch_status_on_release_started_prefetch);

 private:
  base::WeakPtr<PrefetchService> prefetch_service_;
  base::WeakPtr<PrefetchContainer> prefetch_container_;
  std::optional<PrefetchStatus> prefetch_status_on_release_started_prefetch_;
};

}  // namespace content

#endif  // CONTENT_BROWSER_PRELOADING_PREFETCH_PREFETCH_HANDLE_IMPL_H_
