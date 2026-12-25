// Copyright 2012 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "src/logging/counters.h"

#include <iterator>

#include "src/base/atomic-utils.h"

namespace v8::internal {

void StatsTable::SetCounterFunction(CounterLookupCallback f) {
  lookup_function_ = f;
}

std::atomic<int> StatsCounter::disabled_{0};

bool StatsCounter::Enabled() { return GetPtr() != &disabled_; }

std::atomic<int>* StatsCounter::SetupPtrFromStatsTable() {
  // {Init} must have been called.
  DCHECK_NOT_NULL(counters_);
  DCHECK_NOT_NULL(name_);
  int* location = counters_->FindLocation(name_);
  std::atomic<int>* ptr = location ? base::AsAtomicPtr(location) : &disabled_;
#ifdef DEBUG
  std::atomic<int>* old_ptr = ptr_.exchange(ptr, std::memory_order_release);
  DCHECK_IMPLIES(old_ptr, old_ptr == ptr);
#else
  ptr_.store(ptr, std::memory_order_release);
#endif
  return ptr;
}

Counters::Counters()
#ifdef V8_RUNTIME_CALL_STATS
    : runtime_call_stats_(RuntimeCallStats::kMainIsolateThread)
#endif
{
#define SC(name, caption) "c:" #caption,
  static constexpr const char* kStatNames[] = {
      STATS_COUNTER_LIST(SC) STATS_COUNTER_NATIVE_CODE_LIST(SC)};
#undef SC
  static_assert(std::size(kStatNames) == kStatsCount);
  for (size_t i = 0; i < kStatsCount; ++i) {
    stats_[i].Initialize(kStatNames[i], this);
  }
}

void Counters::ResetCounterFunction(CounterLookupCallback f) {
  stats_table_.SetCounterFunction(f);
  for (auto& counter : stats_) counter.Reset(f != nullptr);
}

}  // namespace v8::internal
