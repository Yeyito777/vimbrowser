// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Histogram is an object that aggregates statistics, and can summarize them in
// various forms, including ASCII graphical, HTML, and numerically (as a
// vector of numbers corresponding to each of the aggregating buckets).
// See header file for details and examples.

#include "base/metrics/histogram.h"

#include <inttypes.h>
#include <limits.h>
#include <math.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/compiler_specific.h"
#include "base/debug/alias.h"
#include "base/debug/crash_logging.h"
#include "base/debug/dump_without_crashing.h"
#include "base/logging.h"
#include "base/metrics/dummy_histogram.h"
#include "base/metrics/histogram_functions.h"
#include "base/metrics/metrics_hashes.h"
#include "base/metrics/sample_vector.h"
#include "base/metrics/statistics_recorder.h"
#include "base/notreached.h"
#include "base/pickle.h"
#include "base/strings/string_util.h"
#include "base/synchronization/lock.h"
#include "base/values.h"
#include "build/build_config.h"

namespace base {

namespace {

const char* HistogramValidityToString(
    Histogram::ConstructionArgumentsValidity validity) {
  switch (validity) {
    case Histogram::kOK:
      return "OK";
    case Histogram::kRangeSwapped:
      return "RangeSwapped";
    case Histogram::kRangeTooBig:
      return "RangeTooBig";
    case Histogram::kTooManyBuckets:
      return "TooManyBuckets";
    case Histogram::kBucketsInvalid:
      return "BucketsInvalid";
  }
}

bool ReadHistogramArguments(PickleIterator* iter,
                            std::string* histogram_name,
                            int* flags,
                            int* declared_min,
                            int* declared_max,
                            size_t* bucket_count,
                            uint32_t* range_checksum) {
  uint32_t bucket_count_u32;
  if (!iter->ReadString(histogram_name) || !iter->ReadInt(flags) ||
      !iter->ReadInt(declared_min) || !iter->ReadInt(declared_max) ||
      !iter->ReadUInt32(&bucket_count_u32) ||
      !iter->ReadUInt32(range_checksum)) {
    DLOG(ERROR) << "Pickle error decoding Histogram: " << *histogram_name;
    return false;
  }
  *bucket_count = bucket_count_u32;

  // Since these fields may have come from an untrusted renderer, do additional
  // checks before constructing a local histogram.
  if (*declared_max <= 0 || *declared_min <= 0 ||
      *declared_max < *declared_min ||
      INT_MAX / sizeof(HistogramBase::Count32) <= *bucket_count ||
      *bucket_count < 2) {
    DLOG(ERROR) << "Values error decoding Histogram: " << histogram_name;
    return false;
  }

  // We use the arguments to find or create the local version of the histogram
  // in this process, so we need to clear any IPC flag.
  *flags &= ~HistogramBase::kIPCSerializationSourceFlag;

  return true;
}

bool ValidateRangeChecksum(const HistogramBase& histogram,
                           uint32_t range_checksum) {
  // Normally, |histogram| should have type HISTOGRAM or be inherited from it.
  // However, if it's expired, it will actually be a DUMMY_HISTOGRAM.
  // Skip the checks in that case.
  if (histogram.GetHistogramType() == DUMMY_HISTOGRAM) {
    return true;
  }
  const Histogram& casted_histogram = static_cast<const Histogram&>(histogram);

  return casted_histogram.bucket_ranges()->checksum() == range_checksum;
}

}  // namespace

typedef HistogramBase::Count32 Count32;
typedef HistogramBase::Sample32 Sample32;

// All four bucketed histogram types share lookup, validation, and ownership.
// Build the bucket table and the concrete type only on a registry miss.
HistogramBase* Histogram::FindOrCreate(std::string_view name,
                                       HistogramType type,
                                       Sample32 minimum,
                                       Sample32 maximum,
                                       size_t bucket_count,
                                       int32_t flags,
                                       span<const Sample32> custom_ranges) {
  if (type == HISTOGRAM || type == LINEAR_HISTOGRAM) {
    const auto validity =
        InspectConstructionArguments(name, &minimum, &maximum, &bucket_count);
    if (validity != kOK) {
      SCOPED_CRASH_KEY_STRING256("BadHistogramArgs", "name", std::string(name));
      SCOPED_CRASH_KEY_STRING256("BadHistogramArgs", "validity",
                                 HistogramValidityToString(validity));
      base::debug::DumpWithoutCrashing();
      DLOG(ERROR) << "Histogram " << name << " dropped for invalid parameters.";
      return DummyHistogram::GetInstance();
    }
  }

  const uint64_t name_hash = HashMetricName(name);
  HistogramBase* histogram = StatisticsRecorder::FindHistogram(name_hash, name);
  if (!histogram) {
    BucketRanges* ranges;
    if (type == CUSTOM_HISTOGRAM) {
      std::vector<Sample32> boundaries(custom_ranges.begin(),
                                       custom_ranges.end());
      boundaries.push_back(0);
      boundaries.push_back(kSampleType_MAX);
      std::ranges::sort(boundaries);
      auto removed = std::ranges::unique(boundaries);
      boundaries.erase(removed.begin(), removed.end());
      ranges = new BucketRanges(boundaries.size());
      for (size_t i = 0; i < boundaries.size(); ++i) {
        ranges->set_range(i, boundaries[i]);
      }
      ranges->ResetChecksum();
      bucket_count = ranges->bucket_count();
      minimum = ranges->range(1);
      maximum = ranges->range(bucket_count - 1);
    } else {
      ranges = new BucketRanges(bucket_count + 1);
      if (type == HISTOGRAM) {
        InitializeBucketRanges(minimum, maximum, ranges);
      } else {
        LinearHistogram::InitializeBucketRanges(minimum, maximum, ranges);
      }
    }
    const auto* registered =
        StatisticsRecorder::RegisterOrDeleteDuplicateRanges(ranges);
    DCHECK_EQ(minimum, registered->range(1));
    DCHECK_EQ(maximum, registered->range(bucket_count - 1));
    auto durable = GetPermanentName(name);
    Histogram* candidate;
    switch (type) {
      case HISTOGRAM:
        candidate = new Histogram(durable, name_hash, registered);
        break;
      case LINEAR_HISTOGRAM:
        candidate = new LinearHistogram(durable, name_hash, registered);
        break;
      case BOOLEAN_HISTOGRAM:
        candidate = new BooleanHistogram(durable, name_hash, registered);
        break;
      case CUSTOM_HISTOGRAM:
        candidate = new CustomHistogram(durable, name_hash, registered);
        break;
      default:
        NOTREACHED();
    }
    candidate->SetFlags(flags);
    histogram = StatisticsRecorder::RegisterOrDeleteDuplicate(candidate);
  }

  if (type != histogram->GetHistogramType() ||
      (bucket_count != 0 &&
       !histogram->HasConstructionArguments(minimum, maximum, bucket_count))) {
    // The construction arguments do not match the existing histogram.  This can
    // come about if an extension updates in the middle of a chrome run and has
    // changed one of them, or simply by bad code within Chrome itself.  A NULL
    // return would cause Chrome to crash; better to just record it for later
    // analysis.
    UmaHistogramSparse("Histogram.MismatchedConstructionArguments",
                       static_cast<Sample32>(name_hash));
    DLOG(ERROR) << "Histogram " << name
                << " has mismatched construction arguments";

    // TODO(crbug.com/477033836): Most histograms hitting this are unmapped.
    // Dump to find out which ones. Some known bad histograms are excluded.
    static const std::string_view kKnownBadHistogramsHashes[] = {
        "DevTools.IssueCreated",
        "DevTools.ActionTaken",
        "DevTools.DeveloperResourceLoaded",
        "DevTools.DeveloperResourceScheme",
        "DevTools.ExperimentEnabledAtLaunch",
        "DevTools.PanelShown",
    };
    if (std::ranges::contains(kKnownBadHistogramsHashes, name)) {
      DEBUG_ALIAS_FOR_CSTR(hist_name, std::string(name).c_str(), 32);
      debug::DumpWithoutCrashing();
    }

    return DummyHistogram::GetInstance();
  }
  return histogram;
}

HistogramBase* Histogram::FactoryGet(std::string_view name,
                                     Sample32 minimum,
                                     Sample32 maximum,
                                     size_t bucket_count,
                                     int32_t flags) {
  return FactoryGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* Histogram::FactoryTimeGet(std::string_view name,
                                         TimeDelta minimum,
                                         TimeDelta maximum,
                                         size_t bucket_count,
                                         int32_t flags) {
  return FactoryTimeGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* Histogram::FactoryMicrosecondsTimeGet(std::string_view name,
                                                     TimeDelta minimum,
                                                     TimeDelta maximum,
                                                     size_t bucket_count,
                                                     int32_t flags) {
  return FactoryMicrosecondsTimeGetInternal(name, minimum, maximum,
                                            bucket_count, flags);
}

HistogramBase* Histogram::FactoryGet(const std::string& name,
                                     Sample32 minimum,
                                     Sample32 maximum,
                                     size_t bucket_count,
                                     int32_t flags) {
  return FactoryGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* Histogram::FactoryTimeGet(const std::string& name,
                                         TimeDelta minimum,
                                         TimeDelta maximum,
                                         size_t bucket_count,
                                         int32_t flags) {
  return FactoryTimeGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* Histogram::FactoryMicrosecondsTimeGet(const std::string& name,
                                                     TimeDelta minimum,
                                                     TimeDelta maximum,
                                                     size_t bucket_count,
                                                     int32_t flags) {
  return FactoryMicrosecondsTimeGetInternal(name, minimum, maximum,
                                            bucket_count, flags);
}

HistogramBase* Histogram::FactoryGet(const char* name,
                                     Sample32 minimum,
                                     Sample32 maximum,
                                     size_t bucket_count,
                                     int32_t flags) {
  return FactoryGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* Histogram::FactoryTimeGet(const char* name,
                                         TimeDelta minimum,
                                         TimeDelta maximum,
                                         size_t bucket_count,
                                         int32_t flags) {
  return FactoryTimeGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* Histogram::FactoryMicrosecondsTimeGet(const char* name,
                                                     TimeDelta minimum,
                                                     TimeDelta maximum,
                                                     size_t bucket_count,
                                                     int32_t flags) {
  return FactoryMicrosecondsTimeGetInternal(name, minimum, maximum,
                                            bucket_count, flags);
}

// Calculate what range of values are held in each bucket.
// We have to be careful that we don't pick a ratio between starting points in
// consecutive buckets that is sooo small, that the integer bounds are the same
// (effectively making one bucket get no values).  We need to avoid:
//   ranges(i) == ranges(i + 1)
// To avoid that, we just do a fine-grained bucket width as far as we need to
// until we get a ratio that moves us along at least 2 units at a time.  From
// that bucket onward we do use the exponential growth of buckets.
//
// static
void Histogram::InitializeBucketRanges(Sample32 minimum,
                                       Sample32 maximum,
                                       BucketRanges* ranges) {
  double log_max = log(static_cast<double>(maximum));
  double log_ratio;
  double log_next;
  size_t bucket_index = 1;
  Sample32 current = minimum;
  ranges->set_range(bucket_index, current);
  size_t bucket_count = ranges->bucket_count();

  while (bucket_count > ++bucket_index) {
    double log_current;
    log_current = log(static_cast<double>(current));
    debug::Alias(&log_current);
    // Calculate the count'th root of the range.
    log_ratio = (log_max - log_current) / (bucket_count - bucket_index);
    // See where the next bucket would start.
    log_next = log_current + log_ratio;
    Sample32 next;
    next = static_cast<int>(std::round(exp(log_next)));
    if (next > current) {
      current = next;
    } else {
      ++current;  // Just do a narrow bucket, and keep trying.
    }
    ranges->set_range(bucket_index, current);
  }
  ranges->set_range(ranges->bucket_count(), HistogramBase::kSampleType_MAX);
  ranges->ResetChecksum();
}

// static
const int Histogram::kCommonRaceBasedCountMismatch = 5;

uint32_t Histogram::FindCorruption(const HistogramSamples& samples) const {
  uint32_t inconsistencies = NO_INCONSISTENCIES;
  Sample32 previous_range = -1;  // Bottom range is always 0.
  for (size_t index = 0; index < bucket_count(); ++index) {
    int new_range = ranges(index);
    if (previous_range >= new_range) {
      inconsistencies |= BUCKET_ORDER_ERROR;
    }
    previous_range = new_range;
  }

  if (!bucket_ranges()->HasValidChecksum()) {
    inconsistencies |= RANGE_CHECKSUM_ERROR;
  }

  int64_t delta64 = samples.redundant_count() - samples.TotalCount();
  if (delta64 != 0) {
    int delta = static_cast<int>(delta64);
    if (delta != delta64) {
      delta = INT_MAX;  // Flag all giant errors as INT_MAX.
    }
    if (delta > 0) {
      if (delta > kCommonRaceBasedCountMismatch) {
        inconsistencies |= COUNT_HIGH_ERROR;
      }
    } else {
      DCHECK_GT(0, delta);
      if (-delta > kCommonRaceBasedCountMismatch) {
        inconsistencies |= COUNT_LOW_ERROR;
      }
    }
  }
  return inconsistencies;
}

const BucketRanges* Histogram::bucket_ranges() const {
  return samples_.bucket_ranges();
}

Sample32 Histogram::declared_min() const {
  const BucketRanges* ranges = bucket_ranges();
  if (ranges->bucket_count() < 2) {
    return -1;
  }
  return ranges->range(1);
}

Sample32 Histogram::declared_max() const {
  const BucketRanges* ranges = bucket_ranges();
  if (ranges->bucket_count() < 2) {
    return -1;
  }
  return ranges->range(ranges->bucket_count() - 1);
}

Sample32 Histogram::ranges(size_t i) const {
  return bucket_ranges()->range(i);
}

size_t Histogram::bucket_count() const {
  return bucket_ranges()->bucket_count();
}

// static
Histogram::ConstructionArgumentsValidity
Histogram::InspectConstructionArguments(std::string_view name,
                                        Sample32* minimum,
                                        Sample32* maximum,
                                        size_t* bucket_count) {
  std::optional<ConstructionArgumentsValidity> error;

  // Checks below must be done after any min/max swap.
  if (*minimum > *maximum) {
    DLOG(ERROR) << "Histogram: " << name << " has swapped minimum/maximum";
    error = error.value_or(kRangeSwapped);
    std::swap(*minimum, *maximum);
  }

  // Defensive code for backward compatibility.
  if (*minimum < 1) {
    // TODO(crbug.com/40211696): Temporarily disabled during cleanup.
    // DLOG(ERROR) << "Histogram: " << name << " has bad minimum: " << *minimum;
    *minimum = 1;
    if (*maximum < 1) {
      *maximum = 1;
    }
  }
  if (*maximum >= kSampleType_MAX) {
    DLOG(ERROR) << "Histogram: " << name << " has bad maximum: " << *maximum;
    *maximum = kSampleType_MAX - 1;
  }
  if (*bucket_count > kBucketCount_MAX) {
    UmaHistogramSparse("Histogram.TooManyBuckets.1000",
                       static_cast<Sample32>(HashMetricName(name)));

    // Blink.UseCounter legitimately has more than 1000 entries in its enum.
    if (!StartsWith(name, "Blink.UseCounter")) {
      DLOG(ERROR) << "Histogram: " << name
                  << " has bad bucket_count: " << *bucket_count << " (limit "
                  << kBucketCount_MAX << ")";
      error = error.value_or(kTooManyBuckets);

      // Assume it's a mistake and limit to 100 buckets, plus under and over.
      // If the DCHECK doesn't alert the user then hopefully the small number
      // will be obvious on the dashboard. If not, then it probably wasn't
      // important.
      *bucket_count = 102;
    }
  }

  // Ensure parameters are sane.
  if (*maximum == *minimum) {
    error = error.value_or(kBucketsInvalid);
    *maximum = *minimum + 1;
  }
  if (*bucket_count < 3) {
    error = error.value_or(kBucketsInvalid);
    *bucket_count = 3;
  }
  // The swap at the top of the function guarantees this cast is safe.
  const size_t max_buckets = static_cast<size_t>(*maximum - *minimum + 2);
  if (*bucket_count > max_buckets) {
    error = error.value_or(kBucketsInvalid);
    *bucket_count = max_buckets;
  }

  if (error.has_value()) {
    UmaHistogramSparse("Histogram.BadConstructionArguments",
                       static_cast<Sample32>(HashMetricName(name)));
  }

  return error.value_or(kOK);
}

uint64_t Histogram::name_hash() const {
  return samples_.id();
}

HistogramType Histogram::GetHistogramType() const {
  return HISTOGRAM;
}

bool Histogram::HasConstructionArguments(Sample32 expected_minimum,
                                         Sample32 expected_maximum,
                                         size_t expected_bucket_count) const {
  return (expected_bucket_count == bucket_count() &&
          expected_minimum == declared_min() &&
          expected_maximum == declared_max());
}

void Histogram::Add(int value) {
  AddCount(value, 1);
}

void Histogram::AddCount(int value, int count) {
  DCHECK_EQ(0, ranges(0));
  DCHECK_EQ(kSampleType_MAX, ranges(bucket_count()));

  if (value > kSampleType_MAX - 1) {
    value = kSampleType_MAX - 1;
  }
  if (value < 0) {
    value = 0;
  }
  if (count <= 0) {
    NOTREACHED();
  }
  samples_.Accumulate(value, count);

  if (StatisticsRecorder::have_active_callbacks()) [[unlikely]] {
    FindAndRunCallbacks(value);
  }
}

std::unique_ptr<HistogramSamples> Histogram::SnapshotSamples() const {
  auto snapshot = std::make_unique<SampleVector>(name_hash(), bucket_ranges());
  AutoLock guard(snapshot_lock_);
  snapshot->Add(samples_);
  if (exported_) {
    snapshot->Add(*exported_);
  }
  return snapshot;
}

std::unique_ptr<HistogramSamples> Histogram::SnapshotDelta() {
  auto snapshot = std::make_unique<SampleVector>(name_hash(), bucket_ranges());
  AutoLock guard(snapshot_lock_);
  // Exchange the counters atomically. Writers racing the exchange contribute
  // to this export or the next one. A total snapshot cannot observe a sample
  // in both vectors or in neither during the transfer.
  snapshot->Extract(samples_);
  if (!snapshot->IsDefinitelyEmpty()) {
    if (!exported_) {
      exported_ = std::make_unique<SampleVector>(name_hash(), bucket_ranges());
    }
    exported_->Add(*snapshot);
  }
  return snapshot;
}

bool Histogram::AddSamples(const HistogramSamples& samples) {
  return samples_.Add(samples);
}

bool Histogram::AddSamplesFromPickle(PickleIterator* iter) {
  return samples_.AddFromPickle(iter);
}

base::DictValue Histogram::ToGraphDict() const {
  return SnapshotSamples()->ToGraphDict(histogram_name(), flags());
}

void Histogram::SerializeInfoImpl(Pickle* pickle) const {
  DCHECK(bucket_ranges()->HasValidChecksum());
  pickle->WriteString(histogram_name());
  pickle->WriteInt(flags());
  pickle->WriteInt(declared_min());
  pickle->WriteInt(declared_max());
  // Limited to kBucketCount_MAX, which fits in a uint32_t.
  pickle->WriteUInt32(static_cast<uint32_t>(bucket_count()));
  pickle->WriteUInt32(bucket_ranges()->checksum());
}

Histogram::Histogram(DurableStringView durable_name,
                     uint64_t name_hash,
                     const BucketRanges* ranges)
    : HistogramBase(durable_name), samples_(name_hash, ranges) {}

Histogram::~Histogram() = default;

//------------------------------------------------------------------------------
// Private methods

// static
HistogramBase* Histogram::DeserializeInfoImpl(PickleIterator* iter,
                                              NameMapper mapper) {
  std::string histogram_name;
  int flags;
  int declared_min;
  int declared_max;
  size_t bucket_count;
  uint32_t range_checksum;

  if (!ReadHistogramArguments(iter, &histogram_name, &flags, &declared_min,
                              &declared_max, &bucket_count, &range_checksum)) {
    return nullptr;
  }

  std::string_view name_to_use =
      mapper ? mapper.Run(histogram_name) : histogram_name;
  if (name_to_use.empty()) {
    return nullptr;
  }

  // Find or create the local version of the histogram in this process.
  HistogramBase* histogram = Histogram::FactoryGet(
      name_to_use, declared_min, declared_max, bucket_count, flags);
  if (!histogram) {
    return nullptr;
  }

  // The serialized histogram might be corrupted.
  if (!ValidateRangeChecksum(*histogram, range_checksum)) {
    return nullptr;
  }

  return histogram;
}

// static
HistogramBase* Histogram::FactoryGetInternal(std::string_view name,
                                             Sample32 minimum,
                                             Sample32 maximum,
                                             size_t bucket_count,
                                             int32_t flags) {
  return FindOrCreate(name, HISTOGRAM, minimum, maximum, bucket_count, flags);
}

// static
HistogramBase* Histogram::FactoryTimeGetInternal(std::string_view name,
                                                 TimeDelta minimum,
                                                 TimeDelta maximum,
                                                 size_t bucket_count,
                                                 int32_t flags) {
  DCHECK_LT(minimum.InMilliseconds(), std::numeric_limits<Sample32>::max());
  DCHECK_LT(maximum.InMilliseconds(), std::numeric_limits<Sample32>::max());
  return FactoryGetInternal(
      name, static_cast<Sample32>(minimum.InMilliseconds()),
      static_cast<Sample32>(maximum.InMilliseconds()), bucket_count, flags);
}

// static
HistogramBase* Histogram::FactoryMicrosecondsTimeGetInternal(
    std::string_view name,
    TimeDelta minimum,
    TimeDelta maximum,
    size_t bucket_count,
    int32_t flags) {
  DCHECK_LT(minimum.InMicroseconds(), std::numeric_limits<Sample32>::max());
  DCHECK_LT(maximum.InMicroseconds(), std::numeric_limits<Sample32>::max());
  return FactoryGetInternal(
      name, static_cast<Sample32>(minimum.InMicroseconds()),
      static_cast<Sample32>(maximum.InMicroseconds()), bucket_count, flags);
}

DictValue Histogram::GetParameters() const {
  DictValue params;
  params.Set("type", HistogramTypeToString(GetHistogramType()));
  params.Set("min", declared_min());
  params.Set("max", declared_max());
  params.Set("bucket_count", static_cast<int>(bucket_count()));
  return params;
}

//------------------------------------------------------------------------------
// LinearHistogram: This histogram uses a traditional set of evenly spaced
// buckets.
//------------------------------------------------------------------------------

HistogramBase* LinearHistogram::FactoryGet(std::string_view name,
                                           Sample32 minimum,
                                           Sample32 maximum,
                                           size_t bucket_count,
                                           int32_t flags) {
  return FactoryGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* LinearHistogram::FactoryTimeGet(std::string_view name,
                                               TimeDelta minimum,
                                               TimeDelta maximum,
                                               size_t bucket_count,
                                               int32_t flags) {
  return FactoryTimeGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* LinearHistogram::FactoryGet(const std::string& name,
                                           Sample32 minimum,
                                           Sample32 maximum,
                                           size_t bucket_count,
                                           int32_t flags) {
  return FactoryGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* LinearHistogram::FactoryTimeGet(const std::string& name,
                                               TimeDelta minimum,
                                               TimeDelta maximum,
                                               size_t bucket_count,
                                               int32_t flags) {
  return FactoryTimeGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* LinearHistogram::FactoryGet(const char* name,
                                           Sample32 minimum,
                                           Sample32 maximum,
                                           size_t bucket_count,
                                           int32_t flags) {
  return FactoryGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramBase* LinearHistogram::FactoryTimeGet(const char* name,
                                               TimeDelta minimum,
                                               TimeDelta maximum,
                                               size_t bucket_count,
                                               int32_t flags) {
  return FactoryTimeGetInternal(name, minimum, maximum, bucket_count, flags);
}

HistogramType LinearHistogram::GetHistogramType() const {
  return LINEAR_HISTOGRAM;
}

LinearHistogram::~LinearHistogram() = default;

LinearHistogram::LinearHistogram(DurableStringView durable_name,
                                 uint64_t name_hash,
                                 const BucketRanges* ranges)
    : Histogram(durable_name, name_hash, ranges) {}

// static
void LinearHistogram::InitializeBucketRanges(Sample32 minimum,
                                             Sample32 maximum,
                                             BucketRanges* ranges) {
  double min = minimum;
  double max = maximum;
  size_t bucket_count = ranges->bucket_count();

  for (size_t i = 1; i < bucket_count; ++i) {
    double linear_range =
        (min * (bucket_count - 1 - i) + max * (i - 1)) / (bucket_count - 2);
    auto range = static_cast<Sample32>(linear_range + 0.5);
    ranges->set_range(i, range);
  }
  ranges->set_range(ranges->bucket_count(), HistogramBase::kSampleType_MAX);
  ranges->ResetChecksum();
}

// static
HistogramBase* LinearHistogram::FactoryGetInternal(std::string_view name,
                                                   Sample32 minimum,
                                                   Sample32 maximum,
                                                   size_t bucket_count,
                                                   int32_t flags) {
  // Originally, histograms were required to have at least one sample value
  // plus underflow and overflow buckets. For single-entry enumerations,
  // that one value is usually zero (which IS the underflow bucket)
  // resulting in a |maximum| value of 1 (the exclusive upper-bound) and only
  // the two outlier buckets. Handle this by making max==2 and buckets==3.
  // This usually won't have any cost since the single-value-optimization
  // will be used until the count exceeds 16 bits.
  if (maximum == 1 && bucket_count == 2) {
    maximum = 2;
    bucket_count = 3;
  }

  return FindOrCreate(name, LINEAR_HISTOGRAM, minimum, maximum, bucket_count,
                      flags);
}

// static
HistogramBase* LinearHistogram::FactoryTimeGetInternal(std::string_view name,
                                                       TimeDelta minimum,
                                                       TimeDelta maximum,
                                                       size_t bucket_count,
                                                       int32_t flags) {
  DCHECK_LT(minimum.InMilliseconds(), std::numeric_limits<Sample32>::max());
  DCHECK_LT(maximum.InMilliseconds(), std::numeric_limits<Sample32>::max());
  return FactoryGetInternal(
      name, static_cast<Sample32>(minimum.InMilliseconds()),
      static_cast<Sample32>(maximum.InMilliseconds()), bucket_count, flags);
}

// static
HistogramBase* LinearHistogram::DeserializeInfoImpl(PickleIterator* iter,
                                                    NameMapper mapper) {
  std::string histogram_name;
  int flags;
  int declared_min;
  int declared_max;
  size_t bucket_count;
  uint32_t range_checksum;

  if (!ReadHistogramArguments(iter, &histogram_name, &flags, &declared_min,
                              &declared_max, &bucket_count, &range_checksum)) {
    return nullptr;
  }

  std::string_view name_to_use =
      mapper ? mapper.Run(histogram_name) : histogram_name;
  if (name_to_use.empty()) {
    return nullptr;
  }

  HistogramBase* histogram = LinearHistogram::FactoryGet(
      name_to_use, declared_min, declared_max, bucket_count, flags);
  if (!histogram) {
    return nullptr;
  }

  if (!ValidateRangeChecksum(*histogram, range_checksum)) {
    // The serialized histogram might be corrupted.
    return nullptr;
  }
  return histogram;
}

//------------------------------------------------------------------------------
// ScaledLinearHistogram: This is a wrapper around a LinearHistogram that
// scales input counts.
//------------------------------------------------------------------------------

ScaledLinearHistogram::ScaledLinearHistogram(std::string_view name,
                                             Sample32 minimum,
                                             Sample32 maximum,
                                             size_t bucket_count,
                                             int32_t scale,
                                             int32_t flags)
    : histogram_(LinearHistogram::FactoryGet(name,
                                             minimum,
                                             maximum,
                                             bucket_count,
                                             flags)),
      scale_(scale) {
  DCHECK(histogram_);
  DCHECK_LT(1, scale);
  DCHECK_EQ(1, minimum);
  CHECK_EQ(static_cast<Sample32>(bucket_count), maximum - minimum + 2)
      << " ScaledLinearHistogram requires buckets of size 1";

  // Normally, |histogram_| should have type LINEAR_HISTOGRAM or be
  // inherited from it. However, if it's expired, it will be DUMMY_HISTOGRAM.
  if (histogram_->GetHistogramType() == DUMMY_HISTOGRAM) {
    return;
  }

  DCHECK_EQ(histogram_->GetHistogramType(), LINEAR_HISTOGRAM);
  LinearHistogram* histogram = static_cast<LinearHistogram*>(histogram_);
  remainders_.resize(histogram->bucket_count(), 0);
}

ScaledLinearHistogram::ScaledLinearHistogram(const std::string& name,
                                             Sample32 minimum,
                                             Sample32 maximum,
                                             size_t bucket_count,
                                             int32_t scale,
                                             int32_t flags)
    : ScaledLinearHistogram(std::string_view(name),
                            minimum,
                            maximum,
                            bucket_count,
                            scale,
                            flags) {}

ScaledLinearHistogram::ScaledLinearHistogram(const char* name,
                                             Sample32 minimum,
                                             Sample32 maximum,
                                             size_t bucket_count,
                                             int32_t scale,
                                             int32_t flags)
    : ScaledLinearHistogram(std::string_view(name),
                            minimum,
                            maximum,
                            bucket_count,
                            scale,
                            flags) {}

ScaledLinearHistogram::~ScaledLinearHistogram() = default;

void ScaledLinearHistogram::AddScaledCount(Sample32 value, int64_t count) {
  if (histogram_->GetHistogramType() == DUMMY_HISTOGRAM) {
    return;
  }
  if (count == 0) {
    return;
  }
  if (count < 0) {
    DUMP_WILL_BE_NOTREACHED();
    return;
  }

  DCHECK_EQ(histogram_->GetHistogramType(), LINEAR_HISTOGRAM);
  LinearHistogram* histogram = static_cast<LinearHistogram*>(histogram_);
  const auto max_value = static_cast<Sample32>(histogram->bucket_count() - 1);
  value = std::clamp(value, 0, max_value);

  int64_t scaled_count = count / scale_;
  subtle::Atomic32 remainder = static_cast<int>(count - scaled_count * scale_);

  // ScaledLinearHistogram currently requires 1-to-1 mappings between value
  // and bucket which alleviates the need to do a bucket lookup here (something
  // that is internal to the HistogramSamples object).
  if (remainder > 0) {
    remainder = subtle::NoBarrier_AtomicIncrement(
        &remainders_[static_cast<size_t>(value)], remainder);
    // If remainder passes 1/2 scale, increment main count (thus rounding up).
    // The remainder is decremented by the full scale, though, which will
    // cause it to go negative and thus require another increase by the full
    // scale amount before another bump of the scaled count.
    if (remainder >= scale_ / 2) {
      scaled_count += 1;
      subtle::NoBarrier_AtomicIncrement(
          &remainders_[static_cast<size_t>(value)], -scale_);
    }
  }

  if (scaled_count > 0) {
    int capped_scaled_count = scaled_count > std::numeric_limits<int>::max()
                                  ? std::numeric_limits<int>::max()
                                  : static_cast<int>(scaled_count);
    histogram->AddCount(value, capped_scaled_count);
  }
}

//------------------------------------------------------------------------------
// This section provides implementation for BooleanHistogram.
//------------------------------------------------------------------------------

HistogramBase* BooleanHistogram::FactoryGet(std::string_view name,
                                            int32_t flags) {
  return FactoryGetInternal(name, flags);
}

HistogramBase* BooleanHistogram::FactoryGet(const std::string& name,
                                            int32_t flags) {
  return FactoryGetInternal(name, flags);
}

HistogramBase* BooleanHistogram::FactoryGet(const char* name, int32_t flags) {
  return FactoryGetInternal(name, flags);
}

HistogramType BooleanHistogram::GetHistogramType() const {
  return BOOLEAN_HISTOGRAM;
}

// static
HistogramBase* BooleanHistogram::FactoryGetInternal(std::string_view name,
                                                    int32_t flags) {
  return FindOrCreate(name, BOOLEAN_HISTOGRAM, 1, 2, 3, flags);
}

BooleanHistogram::BooleanHistogram(DurableStringView durable_name,
                                   uint64_t name_hash,
                                   const BucketRanges* ranges)
    : LinearHistogram(durable_name, name_hash, ranges) {}

HistogramBase* BooleanHistogram::DeserializeInfoImpl(PickleIterator* iter,
                                                     NameMapper mapper) {
  std::string histogram_name;
  int flags;
  int declared_min;
  int declared_max;
  size_t bucket_count;
  uint32_t range_checksum;

  if (!ReadHistogramArguments(iter, &histogram_name, &flags, &declared_min,
                              &declared_max, &bucket_count, &range_checksum)) {
    return nullptr;
  }

  std::string_view name_to_use =
      mapper ? mapper.Run(histogram_name) : histogram_name;
  if (name_to_use.empty()) {
    return nullptr;
  }

  HistogramBase* histogram = BooleanHistogram::FactoryGet(name_to_use, flags);
  if (!histogram) {
    return nullptr;
  }

  if (!ValidateRangeChecksum(*histogram, range_checksum)) {
    // The serialized histogram might be corrupted.
    return nullptr;
  }
  return histogram;
}

//------------------------------------------------------------------------------
// CustomHistogram:
//------------------------------------------------------------------------------

HistogramBase* CustomHistogram::FactoryGet(
    std::string_view name,
    const std::vector<Sample32>& custom_ranges,
    int32_t flags) {
  return FactoryGetInternal(name, custom_ranges, flags);
}

HistogramBase* CustomHistogram::FactoryGet(
    const std::string& name,
    const std::vector<Sample32>& custom_ranges,
    int32_t flags) {
  return FactoryGetInternal(name, custom_ranges, flags);
}

HistogramBase* CustomHistogram::FactoryGet(
    const char* name,
    const std::vector<Sample32>& custom_ranges,
    int32_t flags) {
  return FactoryGetInternal(name, custom_ranges, flags);
}

HistogramType CustomHistogram::GetHistogramType() const {
  return CUSTOM_HISTOGRAM;
}

// static
std::vector<Sample32> CustomHistogram::ArrayToCustomEnumRanges(
    base::span<const Sample32> values) {
  std::vector<Sample32> all_values;
  for (Sample32 value : values) {
    all_values.push_back(value);

    // Ensure that a guard bucket is added. If we end up with duplicate
    // values, FactoryGet will take care of removing them.
    all_values.push_back(value + 1);
  }
  return all_values;
}

CustomHistogram::CustomHistogram(DurableStringView durable_name,
                                 uint64_t name_hash,
                                 const BucketRanges* ranges)
    : Histogram(durable_name, name_hash, ranges) {}

void CustomHistogram::SerializeInfoImpl(Pickle* pickle) const {
  Histogram::SerializeInfoImpl(pickle);

  // Serialize ranges. First and last ranges are always 0 and INT_MAX, so don't
  // write them.
  for (size_t i = 1; i < bucket_ranges()->bucket_count(); ++i) {
    pickle->WriteInt(bucket_ranges()->range(i));
  }
}

// static
HistogramBase* CustomHistogram::DeserializeInfoImpl(PickleIterator* iter,
                                                    NameMapper mapper) {
  std::string histogram_name;
  int flags;
  int declared_min;
  int declared_max;
  size_t bucket_count;
  uint32_t range_checksum;

  if (!ReadHistogramArguments(iter, &histogram_name, &flags, &declared_min,
                              &declared_max, &bucket_count, &range_checksum)) {
    return nullptr;
  }

  // First and last ranges are not serialized.
  std::vector<Sample32> sample_ranges(bucket_count - 1);

  for (Sample32& sample : sample_ranges) {
    if (!iter->ReadInt(&sample)) {
      return nullptr;
    }
  }

  std::string_view name_to_use =
      mapper ? mapper.Run(histogram_name) : histogram_name;
  if (name_to_use.empty()) {
    return nullptr;
  }

  HistogramBase* histogram =
      CustomHistogram::FactoryGet(name_to_use, sample_ranges, flags);
  if (!histogram) {
    return nullptr;
  }

  if (!ValidateRangeChecksum(*histogram, range_checksum)) {
    // The serialized histogram might be corrupted.
    return nullptr;
  }
  return histogram;
}

// static
HistogramBase* CustomHistogram::FactoryGetInternal(
    std::string_view name,
    const std::vector<Sample32>& custom_ranges,
    int32_t flags) {
  CHECK(ValidateCustomRanges(custom_ranges));

  return FindOrCreate(name, CUSTOM_HISTOGRAM, 0, 0, 0, flags, custom_ranges);
}

// static
bool CustomHistogram::ValidateCustomRanges(
    const std::vector<Sample32>& custom_ranges) {
  bool has_valid_range = false;
  for (Sample32 sample : custom_ranges) {
    if (sample < 0 || sample > HistogramBase::kSampleType_MAX - 1) {
      return false;
    }
    if (sample != 0) {
      has_valid_range = true;
    }
  }
  return has_valid_range;
}

namespace internal {

namespace {
// The pointer to the atomic const-pointer also needs to be atomic as some
// threads might already be alive when it's set. It requires acquire-release
// semantics to ensure the memory it points to is seen in its initialized state.
constinit std::atomic<const std::atomic<TimeTicks>*> g_last_foreground_time_ref;
}  // namespace

void SetSharedLastForegroundTimeForMetrics(
    const std::atomic<TimeTicks>* last_foreground_time_ref) {
  g_last_foreground_time_ref.store(last_foreground_time_ref,
                                   std::memory_order_release);
}

const std::atomic<TimeTicks>*
GetSharedLastForegroundTimeForMetricsForTesting() {
  return g_last_foreground_time_ref.load(std::memory_order_acquire);
}

bool OverlapsBestEffortRange(TimeTicks sample_time, TimeDelta sample_interval) {
  // std::memory_order_acquire semantics required as documented above to make
  // sure the memory pointed to by the stored `const std::atomic<TimeTicks>*`
  // is initialized from this thread's POV.
  auto last_foreground_time_ref =
      g_last_foreground_time_ref.load(std::memory_order_acquire);
  if (!last_foreground_time_ref) {
    return false;
  }

  // std::memory_order_relaxed is sufficient here as we care about the stored
  // TimeTicks value but don't assume the state of any other shared memory based
  // on the result.
  auto last_foreground_time =
      last_foreground_time_ref->load(std::memory_order_relaxed);
  // `last_foreground_time.is_null()` indicates we're currently under
  // best-effort priority and thus assume overlap. Otherwise we compare whether
  // the range of interest is fully contained within the last time this process
  // was running at a foreground priority.
  return last_foreground_time.is_null() ||
         (sample_time - sample_interval) < last_foreground_time;
}

}  // namespace internal

}  // namespace base
