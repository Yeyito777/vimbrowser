// Linux feature inheritance and local histogram probes. See
// test-platform-base.py.

#include <array>
#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "base/at_exit.h"
#include "base/base_switches.h"
#include "base/check.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/memory/shared_memory_switch.h"
#include "base/metrics/field_trial.h"
#include "base/metrics/field_trial_params.h"
#include "base/metrics/histogram.h"
#include "base/metrics/histogram_delta_serialization.h"
#include "base/metrics/histogram_samples.h"
#include "base/metrics/sample_vector.h"
#include "base/metrics/sparse_histogram.h"
#include "base/metrics/statistics_recorder.h"
#include "base/no_destructor.h"
#include "base/posix/global_descriptors.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/synchronization/waitable_event.h"

namespace {

using base::FeatureList;
using base::FieldTrialList;
#if !defined(PLATFORM_HISTOGRAMS_ONLY)
constexpr int kDescriptor = 17;
BASE_FEATURE(kPlatformDefault, base::FEATURE_ENABLED_BY_DEFAULT);
BASE_FEATURE(kReported, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kConfigured, base::FEATURE_DISABLED_BY_DEFAULT);

void CheckChild(const base::CommandLine& command, const std::string& mode) {
  const bool snapshot = mode != "plain";
  CHECK(command.HasSwitch(switches::kFieldTrialHandle) == snapshot);
  if (snapshot) {
    base::GlobalDescriptors::GetInstance()->Set(kDescriptor, kDescriptor);
  }
  auto list = std::make_unique<FeatureList>();
  FieldTrialList::InitializeChildFeatures(command, list.get());
  CHECK(list->IsFeatureOverriddenFromCommandLine(
      "Disabled", FeatureList::OVERRIDE_DISABLE_FEATURE));
  CHECK(list->IsFeatureOverriddenFromCommandLine(
      "Reported", FeatureList::OVERRIDE_ENABLE_FEATURE));
  CHECK(list->IsFeatureOverridden("KeepDefault") == (mode == "default"));
  FeatureList::SetInstance(std::move(list));
  CHECK(!FeatureList::IsEnabled(kPlatformDefault));
  if (mode == "trials") {
    CHECK(FieldTrialList::IsTrialActive("AlreadyActive"));
    CHECK(FieldTrialList::IsTrialActive("Private"));
    CHECK(!FieldTrialList::IsTrialActive("Report"));
    CHECK(!FieldTrialList::IsTrialActive("Study"));
    base::FieldTrial::ActiveGroups active;
    FieldTrialList::GetActiveFieldTrialGroups(&active);
    CHECK(active.size() == 1);
    CHECK(active[0].trial_name == "AlreadyActive");
    CHECK(active[0].group_name == "Chosen");
    CHECK(active[0].is_overridden);
    CHECK(FeatureList::IsEnabled(kReported));
    CHECK(FieldTrialList::IsTrialActive("Report"));
    CHECK(FeatureList::IsEnabled(kConfigured));
    CHECK(FieldTrialList::IsTrialActive("Study"));
    base::FieldTrialParams params;
    CHECK(base::GetFieldTrialParamsByFeature(kConfigured, &params));
    CHECK(params.size() == 2);
    CHECK(params.at("empty").empty());
    CHECK(params.at("text") == "punctuation:/%,.<*");
  }
}

void Launch(const base::CommandLine& command, const std::string& mode) {
  auto list = std::make_unique<FeatureList>();
  list->InitFromCommandLine(mode == "default" ? "Reported,Disabled,*KeepDefault"
                                              : "Reported,Disabled",
                            "Disabled");
  list->RegisterExtraFeatureOverrides(
      {{std::cref(kPlatformDefault), FeatureList::OVERRIDE_DISABLE_FEATURE}});
  if (mode == "trials") {
    CHECK(
        FieldTrialList::CreateTrialsFromString("*AlreadyActive/Chosen/", true));
    FieldTrialList::CreateFieldTrial("Private", "Low", true)->Activate();
    list->AssociateReportingFieldTrial(
        "Reported", FeatureList::OVERRIDE_ENABLE_FEATURE,
        FieldTrialList::CreateFieldTrial("Report", "Pending"));
    CHECK(base::AssociateFieldTrialParams(
        "Study", "Group", {{"empty", ""}, {"text", "punctuation:/%,.<*"}}));
    list->RegisterFieldTrialOverride(
        "Configured", FeatureList::OVERRIDE_ENABLE_FEATURE,
        FieldTrialList::CreateFieldTrial("Study", "Group"));
  }
  FeatureList::SetInstance(std::move(list));

  base::CommandLine child(command.GetProgram());
  child.AppendSwitch("child");
  child.AppendSwitchASCII("mode", mode);
  base::LaunchOptions options;
  base::shared_memory::SharedMemorySwitch transport(switches::kFieldTrialHandle,
                                                    0, kDescriptor);
  FieldTrialList::PopulateLaunchOptionsWithFieldTrialState(&transport, &child,
                                                           &options);
  auto& fd = transport.out_descriptor_to_share;
  CHECK(fd.is_valid() == (mode != "plain"));
  if (fd.is_valid()) {
    options.fds_to_remap.emplace_back(fd.get(), kDescriptor);
  }
  auto process = base::LaunchProcess(child, options);
  int status;
  CHECK(process.WaitForExit(&status));
  CHECK(status == 0);
}

#endif

// Deltas taken by concurrent exporters must partition the samples. Total
// snapshots (as used by CDP) must still include every exported sample.
void ExerciseDeltas(base::HistogramBase* histogram) {
  constexpr int kWriters = 4;
  constexpr int kReaders = 2;
  constexpr int kPairs = 20000;
  std::atomic<int> remaining = kWriters;
  base::WaitableEvent start;
  std::array<int64_t, kReaders> count{}, sum{};
  std::vector<std::thread> threads;
  for (int i = 0; i < kWriters; ++i) {
    threads.emplace_back([&] {
      start.Wait();
      for (int j = 0; j < kPairs; ++j) {
        histogram->Add(1);
        histogram->Add(7);
      }
      --remaining;
    });
  }
  for (int i = 0; i < kReaders; ++i) {
    threads.emplace_back([&, i] {
      start.Wait();
      do {
        auto delta = histogram->SnapshotDelta();
        count[i] += delta->TotalCount();
        sum[i] += delta->sum();
        CHECK(histogram->SnapshotSamples()->TotalCount() >= 0);
      } while (remaining.load() != 0);
    });
  }
  start.Signal();
  for (auto& thread : threads) {
    thread.join();
  }
  auto last = histogram->SnapshotDelta();
  CHECK(count[0] + count[1] + last->TotalCount() == 2 * kWriters * kPairs);
  CHECK(sum[0] + sum[1] + last->sum() == 8 * kWriters * kPairs);
  CHECK(histogram->SnapshotDelta()->TotalCount() == 0);
  auto all = histogram->SnapshotSamples();
  CHECK(all->GetCount(1) == kWriters * kPairs);
  CHECK(all->GetCount(7) == kWriters * kPairs);
  CHECK(all->sum() == 8 * kWriters * kPairs);
  CHECK(all->redundant_count() == 2 * kWriters * kPairs);
}

void CheckRoundTrip() {
  struct Case {
    base::HistogramBase* source;
    base::HistogramType type;
    int value;
  };
  const Case cases[] = {
      {base::Histogram::FactoryGet("RoundTrip.Exp", 1, 100, 10, 0),
       base::HISTOGRAM, 32},
      {base::LinearHistogram::FactoryGet("RoundTrip.Linear", 1, 10, 11, 0),
       base::LINEAR_HISTOGRAM, 8},
      {base::BooleanHistogram::FactoryGet("RoundTrip.Bool", 0),
       base::BOOLEAN_HISTOGRAM, 1},
      {base::CustomHistogram::FactoryGet("RoundTrip.Custom", {3, 1, 3, 7}, 0),
       base::CUSTOM_HISTOGRAM, 6},
      {base::SparseHistogram::FactoryGet("RoundTrip.Sparse", 0),
       base::SPARSE_HISTOGRAM, -56789},
  };
  for (const auto& test : cases) {
    test.source->AddCount(test.value, 3);
  }
  auto first = base::SerializeHistogramDeltas();
  auto second = base::SerializeHistogramDeltas();
  // Use an independent registry just like the browser receiving child data.
  auto receiver = base::StatisticsRecorder::CreateTemporaryForTesting();
  base::MergeHistogramDeltas(first);
  base::MergeHistogramDeltas(second);
  for (const auto& test : cases) {
    auto* histogram =
        base::StatisticsRecorder::FindHistogram(test.source->histogram_name());
    CHECK(histogram);
    CHECK(histogram != test.source);
    CHECK(histogram->GetHistogramType() == test.type);
    auto all = histogram->SnapshotSamples();
    CHECK(all->GetCount(test.value) == 3);
    CHECK(all->TotalCount() == 3);
    CHECK(all->sum() == 3 * test.value);
  }
}

void CheckRegistrationAndCallbacks() {
  base::WaitableEvent start;
  std::array<base::HistogramBase*, 8> registered{};
  std::vector<std::thread> threads;
  for (auto& slot : registered) {
    threads.emplace_back([&start, &slot] {
      start.Wait();
      slot = base::Histogram::FactoryGet("Race", 1, 100, 10, 0);
      slot->Add(17);
    });
  }
  start.Signal();
  for (auto& thread : threads) {
    thread.join();
  }
  for (auto* histogram : registered) {
    CHECK(histogram == registered.front());
  }
  CHECK(registered.front()->SnapshotSamples()->GetCount(17) == 8);

  // A tracing client can re-enter the registry and take its own snapshot.
  static int callbacks = 0;
  auto* sparse = base::SparseHistogram::FactoryGet("Callback.Sparse", 0);
  auto* dense = base::BooleanHistogram::FactoryGet("Callback.Dense", 0);
  base::StatisticsRecorder::SetGlobalSampleCallback(
      [](std::string_view name, uint64_t hash, int sample,
         std::optional<uint64_t>) {
        if (!name.starts_with("Callback.")) {
          return;
        }
        auto* h = base::StatisticsRecorder::FindHistogram(hash, name);
        CHECK(h);
        CHECK(h->SnapshotSamples()->GetCount(sample) == 1);
        ++callbacks;
      });
  sparse->Add(-10);
  dense->Add(1);
  base::StatisticsRecorder::SetGlobalSampleCallback(nullptr);
  dense->Add(0);
  CHECK(callbacks == 2);
}

void CheckHistograms() {
  CheckRegistrationAndCallbacks();
  CheckRoundTrip();
  auto* dense = base::LinearHistogram::FactoryGet("Dense", 1, 10, 11, 0);
  auto* sparse = base::SparseHistogram::FactoryGet("Sparse", 0);
  ExerciseDeltas(dense);
  ExerciseDeltas(sparse);
  sparse->Add(-12345);
  CHECK(sparse->SnapshotDelta()->GetCount(-12345) == 1);
  dense->Add(5);
  auto deltas = base::SerializeHistogramDeltas();
  CHECK(!deltas.empty());
  base::MergeHistogramDeltas(deltas);
  CHECK(dense->SnapshotSamples()->GetCount(5) == 1);
  // DNS also creates sample vectors directly, outside the histogram registry.
  base::SampleVector rtt(static_cast<base::Histogram*>(dense)->bucket_ranges());
  rtt.Accumulate(2, 65535);
  rtt.Accumulate(2, 1);
  rtt.Accumulate(8, 5);
  CHECK(rtt.GetCount(2) == 65536);
  CHECK(rtt.GetCount(8) == 5);
  CHECK(rtt.TotalCount() == 65541);
}

// Compare growth after warming the allocator. This is a cost per live
// histogram, not a projection of how many a real browser creates.
long AnonymousKiB() {
  auto* file = std::fopen("/proc/self/smaps_rollup", "r");
  CHECK(file);
  char line[256];
  long value = -1;
  while (std::fgets(line, sizeof(line), file)) {
    if (std::sscanf(line, "Pss_Anon: %ld", &value) == 1) {
      break;
    }
  }
  std::fclose(file);
  CHECK(value > 0);
  return value;
}

void MeasureHistograms() {
  constexpr int kWarm = 1000;
  constexpr int kCount = 20000;
  long before = 0;
  for (int i = 0; i < kWarm + kCount; ++i) {
    if (i == kWarm) {
      before = AnonymousKiB();
    }
    auto* h = base::Histogram::FactoryGet("Probe." + std::to_string(i), 1, 1000,
                                          50, base::HistogramBase::kNoFlags);
    h->Add(5);
  }
  std::printf("Dense histogram Pss_Anon growth for %d names: %ld KiB\n", kCount,
              AnonymousKiB() - before);
}

}  // namespace

int main(int argc, char** argv) {
  base::AtExitManager at_exit;
  base::CommandLine::Init(argc, argv);
  const auto& command = *base::CommandLine::ForCurrentProcess();
  const auto mode = command.GetSwitchValueASCII("mode");
  static base::NoDestructor<FieldTrialList> trials;
  if (mode == "histograms" || mode == "memory") {
    FeatureList::SetInstance(std::make_unique<FeatureList>());
    if (mode == "memory") {
      MeasureHistograms();
    } else {
      CheckHistograms();
    }
#if !defined(PLATFORM_HISTOGRAMS_ONLY)
  } else if (command.HasSwitch("child")) {
    CheckChild(command, mode);
  } else {
    Launch(command, mode);
#endif
  }
}
