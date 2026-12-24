// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/preloading/prefetch/prefetch_servable_state.h"

#include "base/check_op.h"
#include "base/notreached.h"
#include "content/browser/preloading/prefetch/prefetch_container.h"
#include "content/browser/preloading/prefetch/prefetch_match_resolver.h"

namespace content {

CONTENT_EXPORT std::ostream& operator<<(std::ostream& ostream,
                                        PrefetchServableState servable_state) {
  switch (servable_state) {
    case PrefetchServableState::kNotServable:
      return ostream << "NotServable";
    case PrefetchServableState::kServable:
      return ostream << "Servable";
    case PrefetchServableState::kShouldBlockUntilHeadReceived:
      return ostream << "ShouldBlockUntilHeadReceived";
  }
}

PrefetchMatchResolverAction::PrefetchMatchResolverAction(
    ActionKind kind,
    PrefetchContainer::LoadState prefetch_container_load_state,
    std::optional<bool> is_expired)
    : kind_(kind),
      prefetch_container_load_state_(prefetch_container_load_state),
      is_expired_(is_expired) {
  CHECK_EQ(is_expired.has_value(), kind == ActionKind::kMaybeServe);
}

PrefetchMatchResolverAction::~PrefetchMatchResolverAction() = default;

PrefetchServableState PrefetchMatchResolverAction::ToServableState() const {
  switch (kind_) {
    case ActionKind::kDrop:
      return PrefetchServableState::kNotServable;
    case ActionKind::kWait:
      switch (prefetch_container_load_state_) {
        case PrefetchContainer::LoadState::kStarted:
          return PrefetchServableState::kShouldBlockUntilHeadReceived;
        case PrefetchContainer::LoadState::kNotStarted:
        case PrefetchContainer::LoadState::kEligible:
        case PrefetchContainer::LoadState::kDeterminedHead:
        case PrefetchContainer::LoadState::kCompleted:
        case PrefetchContainer::LoadState::kFailedIneligible:
        case PrefetchContainer::LoadState::kFailedDeterminedHead:
        case PrefetchContainer::LoadState::kFailed:
          NOTREACHED();
      }
    case ActionKind::kMaybeServe:
      if (is_expired_.value()) {
        return PrefetchServableState::kNotServable;
      } else {
        return PrefetchServableState::kServable;
      }
  }
}

}  // namespace content
