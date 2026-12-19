// Copyright 2012 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "src/logging/counters.h"

#include <iterator>

#include "src/base/atomic-utils.h"
#include "src/base/platform/elapsed-timer.h"
#include "src/base/platform/time.h"
#include "src/builtins/builtins-definitions.h"
#include "src/execution/isolate.h"
#include "src/execution/thread-id.h"
#include "src/logging/log-inl.h"
#include "src/logging/log.h"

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

void Histogram::AddSample(int sample) {
  if (void* handle = histogram_.load(std::memory_order_acquire)) {
    counters_->AddHistogramSample(handle, sample);
  }
}

void Histogram::Create() {
  base::RecursiveMutexGuard guard(&counters_->histogram_creation_mutex_);
  if (histogram_.load(std::memory_order_relaxed) == nullptr) {
    void* handle = counters_->stats_table_.CreateHistogram(name(), min(), max(),
                                                           num_buckets());
    histogram_.store(handle, std::memory_order_release);
  }
}

void TimedHistogram::Stop(base::ElapsedTimer* timer) {
  DCHECK(Enabled());
  AddTimedSample(timer->Elapsed());
  timer->Stop();
}

void TimedHistogram::AddTimedSample(base::TimeDelta sample) {
  if (Enabled()) {
    int64_t sample_int = resolution() == TimedHistogramResolution::MICROSECOND
                             ? sample.InMicroseconds()
                             : sample.InMilliseconds();
    AddSample(static_cast<int>(sample_int));
  }
}

void TimedHistogram::RecordAbandon(base::ElapsedTimer* timer,
                                   Isolate* isolate) {
  if (Enabled()) {
    DCHECK(timer->IsStarted());
    timer->Stop();
    int64_t sample = resolution() == TimedHistogramResolution::MICROSECOND
                         ? base::TimeDelta::Max().InMicroseconds()
                         : base::TimeDelta::Max().InMilliseconds();
    AddSample(static_cast<int>(sample));
  }
  if (isolate != nullptr) {
    V8FileLogger::CallEventLogger(isolate, name(), v8::LogEventStatus::kEnd,
                                  true);
  }
}

#ifdef DEBUG
bool TimedHistogram::ToggleRunningState(bool expect_to_run) const {
#if __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#endif
  static thread_local std::unordered_map<const TimedHistogram*, bool>
      active_timer;
#if __clang__
#pragma clang diagnostic pop
#endif
  bool is_running = active_timer[this];
  DCHECK_NE(is_running, expect_to_run);
  active_timer[this] = !is_running;
  return true;
}
#endif

Counters::Counters(Isolate* isolate)
    :
#ifdef V8_RUNTIME_CALL_STATS
      runtime_call_stats_(RuntimeCallStats::kMainIsolateThread),
      worker_thread_runtime_call_stats_(),
#endif
      isolate_(isolate) {
  // Generate metadata once. Each typed array has the same order as its
  // corresponding indices in Counters.
  constexpr int kTimerBuckets = 50;
  // clang-format off
  static constexpr Histogram::Descriptor kHistograms[] = {
#define HR(name, caption, min, max, buckets) {#caption, min, max, buckets},
#define HP(name, caption) {#caption, 0, 101, 100},
#define HM(name, caption) {#caption, 1000, 500000, 50},
    HISTOGRAM_RANGE_LIST(HR)
    HISTOGRAM_PERCENTAGE_LIST(HP)
    HISTOGRAM_LEGACY_MEMORY_LIST(HM)
#if V8_ENABLE_DRUMBRAKE
    HISTOGRAM_RANGE_LIST_SLOW(HR)
#endif
#undef HR
#undef HP
#undef HM
  };
#define HT(name, caption, max, res) \
  {#caption, 0, max, kTimerBuckets, TimedHistogramResolution::res},
  static constexpr Histogram::Descriptor kNested[] = {
      NESTED_TIMED_HISTOGRAM_LIST(HT) NESTED_TIMED_HISTOGRAM_LIST_SLOW(HT)};
  static constexpr Histogram::Descriptor kTimed[] = {TIMED_HISTOGRAM_LIST(HT)};
#undef HT
#define AHT(name, caption) {#caption, 0, 10000000, kTimerBuckets},
  static constexpr Histogram::Descriptor kAggregated[] = {
      AGGREGATABLE_HISTOGRAM_TIMER_LIST(AHT)};
#undef AHT
#define SC(name, caption) "c:" #caption,
  static constexpr const char* kStatNames[] = {
      STATS_COUNTER_LIST(SC) STATS_COUNTER_NATIVE_CODE_LIST(SC)};
#undef SC
  // clang-format on

  auto bind = [this]<class H, size_t N>(
                  H(&entries)[N], const Histogram::Descriptor(&metadata)[N]) {
    for (size_t i = 0; i < N; ++i) {
      entries[i].descriptor_ = &metadata[i];
      entries[i].counters_ = this;
    }
  };
  bind(histograms_, kHistograms);
  bind(nested_, kNested);
  bind(timed_, kTimed);
  bind(aggregated_, kAggregated);
  static_assert(std::size(kStatNames) == kStatsCount);
  for (size_t i = 0; i < kStatsCount; ++i) {
    stats_[i].Initialize(kStatNames[i], this);
  }
}

void Counters::ResetCounterFunction(CounterLookupCallback f) {
  stats_table_.SetCounterFunction(f);
  for (auto& counter : stats_) counter.Reset(f != nullptr);
}

void Counters::ResetCreateHistogramFunction(CreateHistogramCallback f) {
  base::RecursiveMutexGuard guard(&histogram_creation_mutex_);
  stats_table_.SetCreateHistogramFunction(f);
  for (auto& histogram : histograms_) histogram.Reset();
  for (auto& histogram : nested_) histogram.Reset();
  for (auto& histogram : timed_) histogram.Reset();
  for (auto& histogram : aggregated_) histogram.Reset();
}

void DelayedCounterUpdates::PublishImpl(Isolate* isolate) {
  std::vector<AnyUpdate> updates;
  {
    base::MutexGuard mutex_guard{&mutex_};
    updates.swap(outstanding_updates_);
    has_updates_.store(false, std::memory_order_relaxed);
  }
  for (const auto& update : updates) {
    if (const HistogramUpdate* histogram_update =
            std::get_if<HistogramUpdate>(&update)) {
      Histogram* histogram = (isolate->counters()->*histogram_update->fn)();
      histogram->AddSample(histogram_update->sample);
    } else if (const TimedHistogramUpdate* timed_histogram_update =
                   std::get_if<TimedHistogramUpdate>(&update)) {
      TimedHistogram* histogram =
          (isolate->counters()->*timed_histogram_update->fn)();
      histogram->AddTimedSample(timed_histogram_update->sample);
    } else {
      StatsCounterUpdate stats_counter_update =
          std::get<StatsCounterUpdate>(update);
      StatsCounter* stats_counter =
          (isolate->counters()->*stats_counter_update.fn)();
      stats_counter->Increment(stats_counter_update.increment);
    }
  }
}

}  // namespace v8::internal
