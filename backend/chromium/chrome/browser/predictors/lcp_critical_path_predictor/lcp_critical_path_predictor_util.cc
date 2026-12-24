// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/predictors/lcp_critical_path_predictor/lcp_critical_path_predictor_util.h"

#include <algorithm>
#include <utility>

#include "base/logging.h"
#include "base/metrics/histogram_functions.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/stringprintf.h"
#include "base/trace_event/trace_event.h"
#include "chrome/browser/predictors/resource_prefetch_predictor_tables.h"
#include "net/base/url_util.h"
#include "third_party/blink/public/common/features.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace predictors {

namespace {

constexpr std::string_view kLcppTableName = "lcp_critical_path_predictor";
constexpr std::string_view kLcppTableNameInitiatorOrigin =
    "lcp_critical_path_predictor_initiator_origin";
const char kCreateProtoTableStatementTemplate[] =
    "CREATE TABLE %s ( "
    "key TEXT, "
    "proto BLOB, "
    "PRIMARY KEY(key))";

// The histogram of the locators kept for one page. See
// `LcppFrequencyStatDataUpdater` for what the two numbers mean.
constexpr int kLocatorSlidingWindowSize = 1000;
constexpr int kLocatorMaxHistogramBuckets = 10;

double SumOfFrequency(const std::map<std::string, double>& histogram,
                      double other_bucket_frequency) {
  double sum = other_bucket_frequency;
  for (const auto& it : histogram) {
    sum += it.second;
  }
  return sum;
}

// This class implements the algorithm to update the
// `LcppStringFrequencyStatData` with given entries.
//
// The class is used in three steps.
// 1. Instantiate.
// 2. Update (You can repeat this step if there is multiple inputs).
// 3. Extract.
// e.g.
// ```
// // Instantiate.
// LcppFrequencyStatDataUpdater updater =
// LcppFrequencyStatDataUpdater::FromLcppStringFrequencyStatData(
//    sliding_window_size, max_histogram_buckets,
//    *key_stat.mutable_key_frequency_stat());
// // Update.
// updater.Update(key);
// // Extract.
// *key_stat.mutable_key_frequency_stat() =
//     updater.ToLcppStringFrequencyStatData();
// ```
//
// The algorithm takes two parameters:
// - sliding_window_size
// - max_histogram_buckets
//
// `sliding_window_size` is a virtual sliding window size that builds
// histogram.
// `max_histogram_buckets` is a bucket count that actually can be saved
// in the database. If the histogram has more buckets than
// `max_histogram_buckets`, this algorithm sums up the less frequent
// buckets, and stores them in a single "other_bucket" called
// `other_bucket_frequency`.
//
// <Conceptual model of sliding window and histogram>
//
// <------ sliding window ------->
// +-----------------------------+                 <- data feed
// | /#a   /#a   /#a   /#b   /#b | /#b   /#c   /#d   /#c   /#d
// +-----------------------------+
//  => histogram: {/#a: 3, /#b: 2}
//
//       <------ sliding window ------->
//       +-----------------------------+
//   /#a | /#a   /#a   /#b   /#b   /#b | /#c   /#d   /#c   /#d
//       +-----------------------------+
//        => histogram: {/#a: 2, /#b: 3}
//
//             <------ sliding window ------->
//             +-----------------------------+
//   /#a   /#a | /#a   /#b   /#b   /#b   /#c | /#d   /#c   /#d
//             +-----------------------------+
//              => histogram: {/#a: 1, /#b: 3, /#c: 1}
//
// The above sliding window model has the following two problems for us.
//
// - [Problem_1] We need to keep the entire data inside the sliding
//               window to know which item is the first item inside
//               the sliding window. But we don't want to keep such
//               large data.
// - [Problem_2] The histogram can be large if the items don't have
//               overlap. We don't want to keep a large histogram.
//
// To address [Problem_1], we decided not to use the first item
// inside the sliding window. Instead, We decided to reduce the
// weight of the item.
//
// histogram: {/#a: 3, /#b: 2}
// => histogram: {/#a: {1, 1, 1}, /#b: {1, 1}}
//
// To add new item "/#c", Reduce the item weight, and add "/#c".
//
// histogram: {/#a: {4/5, 4/5, 4/5}, /#b: {4/5, 4/5}, /#c: {1}}
//
// To address [Problem_2], we decided to introduce an "others"
// bucket.
//
// histogram: {/#a: 5, /#b: 3, /#c: 2, /#d: 2}
//
// To reduce the bucket count under 3 buckets, we merge /#c and /#d
// buckets into an <other> bucket.
//
// histogram: {/#a: 5, /#b: 3, <other>: 4}
//
// For more information, please see:
// https://docs.google.com/document/d/1T80d4xW8xIEqfo792g1nC1deFqzMraunFJW_5ft4ziQ/edit
class LcppFrequencyStatDataUpdater {
 public:
  ~LcppFrequencyStatDataUpdater() = default;
  LcppFrequencyStatDataUpdater(const LcppFrequencyStatDataUpdater&) = delete;
  const LcppFrequencyStatDataUpdater& operator=(
      const LcppFrequencyStatDataUpdater&) = delete;

  static LcppFrequencyStatDataUpdater FromLcppStringFrequencyStatData(
      int sliding_window_size,
      int max_histogram_buckets,
      const LcppStringFrequencyStatData& lcpp_stat_data) {
    // Prepare working variables (histogram and other_bucket_frequency) from
    // proto. If the data is corrupted, the previous data will be cleared.
    bool corrupted = false;
    double other_bucket_frequency = lcpp_stat_data.other_bucket_frequency();
    if (other_bucket_frequency < 0 ||
        lcpp_stat_data.main_buckets().size() >
            base::saturated_cast<size_t>(max_histogram_buckets)) {
      corrupted = true;
    }
    std::map<std::string, double> histogram;
    for (const auto& [entry, frequency] : lcpp_stat_data.main_buckets()) {
      if (corrupted || entry.empty() || frequency < 0.0) {
        corrupted = true;
        break;
      }
      histogram.insert_or_assign(entry, frequency);
    }
    if (corrupted) {
      other_bucket_frequency = 0;
      histogram.clear();
    }
    return {sliding_window_size, max_histogram_buckets, histogram,
            other_bucket_frequency};
  }

  static LcppFrequencyStatDataUpdater FromLcpElementLocatorStat(
      int sliding_window_size,
      int max_histogram_buckets,
      const LcpElementLocatorStat& lcp_element_locator_stat) {
    // Prepare working variables (histogram and other_bucket_frequency) from
    // proto. If the data is corrupted, the previous data will be cleared.
    bool corrupted = false;
    double other_bucket_frequency =
        lcp_element_locator_stat.other_bucket_frequency();
    if (other_bucket_frequency < 0 ||
        lcp_element_locator_stat.lcp_element_locator_buckets_size() >
            max_histogram_buckets) {
      corrupted = true;
    }
    std::map<std::string, double> histogram;
    for (const auto& it :
         lcp_element_locator_stat.lcp_element_locator_buckets()) {
      if (corrupted || !it.has_lcp_element_locator() || !it.has_frequency() ||
          it.frequency() < 0.0) {
        corrupted = true;
        break;
      }
      histogram.insert_or_assign(it.lcp_element_locator(), it.frequency());
    }
    if (corrupted) {
      other_bucket_frequency = 0;
      histogram.clear();
    }
    return {sliding_window_size, max_histogram_buckets, histogram,
            other_bucket_frequency};
  }

  void Update(const std::string& new_entry) {
    // If there is no room to add a `new_entry` (the capacity is
    // the same as the sliding window size), create a room by discounting the
    // existing histogram frequency.
    {
      double sum_of_frequency =
          SumOfFrequency(histogram_, other_bucket_frequency_);
      if (1.0 + sum_of_frequency > sliding_window_size_) {
        // The following `discount` has to be a value such that:
        // 1 + sum_of_frequency == sliding_window_size_.
        double discount =
            (1.0 + sum_of_frequency - sliding_window_size_) / sum_of_frequency;
        for (auto it = histogram_.begin(); it != histogram_.end();) {
          it->second -= it->second * discount;
          // Remove item that has too small frequency.
          if (it->second < 1e-7) {
            it = histogram_.erase(it);
          } else {
            ++it;
          }
        }
        other_bucket_frequency_ -= other_bucket_frequency_ * discount;
      }
    }

    // Now we have one free space to store a new entry.
    // (`SumOfFrequency()` takes time. Hence `DCHECK_LE` is used.)
    // Adds `1e-5` to avoid floating point errors.
    DCHECK_LE(1 + SumOfFrequency(histogram_, other_bucket_frequency_),
              sliding_window_size_ + 1e-5);

    // Store new_entry.
    {
      auto it = histogram_.emplace(new_entry, 1);
      if (!it.second) {
        ++it.first->second;
      }
    }

    // Before saving histogram, we need to reduce the count of buckets less
    // than `max_histogram_buckets`. If the bucket count is more than
    // `max_histogram_buckets`, we can merge the least frequent bucket into
    // other_bucket.
    if (histogram_.size() >
        base::saturated_cast<size_t>(max_histogram_buckets_)) {
      const auto& least_frequent_bucket =
          std::min_element(histogram_.begin(), histogram_.end(),
                           [](const auto& lhs, const auto& rhs) {
                             return lhs.second < rhs.second;
                           });
      other_bucket_frequency_ += least_frequent_bucket->second;
      dropped_entries_.push_back(least_frequent_bucket->first);
      histogram_.erase(least_frequent_bucket);
    }
  }

  LcppStringFrequencyStatData ToLcppStringFrequencyStatData() {
    LcppStringFrequencyStatData out_data;
    // Copy the results (histogram and other_bucket_frequency) into proto.
    out_data.set_other_bucket_frequency(other_bucket_frequency_);

    for (const auto& [entry, frequency] : histogram_) {
      out_data.mutable_main_buckets()->insert({entry, frequency});
    }
    return out_data;
  }

  LcpElementLocatorStat ToLcpElementLocatorStat() {
    LcpElementLocatorStat lcp_element_locator_stat;
    // Copy the results (histogram and other_bucket_frequency) into proto.
    lcp_element_locator_stat.set_other_bucket_frequency(
        other_bucket_frequency_);
    for (const auto& bucket : histogram_) {
      auto* bucket_to_add =
          lcp_element_locator_stat.add_lcp_element_locator_buckets();
      bucket_to_add->set_lcp_element_locator(bucket.first);
      bucket_to_add->set_frequency(bucket.second);
    }
    return lcp_element_locator_stat;
  }

  const std::vector<std::string>& dropped_entries() const {
    return dropped_entries_;
  }

 private:
  LcppFrequencyStatDataUpdater(int sliding_window_size,
                               int max_histogram_buckets,
                               const std::map<std::string, double>& histogram,
                               double other_bucket_frequency)
      : sliding_window_size_(sliding_window_size),
        max_histogram_buckets_(max_histogram_buckets),
        histogram_(histogram),
        other_bucket_frequency_(other_bucket_frequency) {}

  const int sliding_window_size_;
  const int max_histogram_buckets_;
  std::map<std::string, double> histogram_;
  double other_bucket_frequency_;
  std::vector<std::string> dropped_entries_;
};

bool RecordLcpElementLocator(const std::string& lcp_element_locator,
                             LcppStat& stat) {
  if (lcp_element_locator.empty() ||
      lcp_element_locator.size() >
          ResourcePrefetchPredictorTables::kMaxStringLength) {
    return false;
  }

  LcppFrequencyStatDataUpdater updater =
      LcppFrequencyStatDataUpdater::FromLcpElementLocatorStat(
          kLocatorSlidingWindowSize, kLocatorMaxHistogramBuckets,
          stat.lcp_element_locator_stat());
  updater.Update(lcp_element_locator);
  *stat.mutable_lcp_element_locator_stat() = updater.ToLcpElementLocatorStat();
  return true;
}

bool IsValidLcpElementLocatorHistogram(
    const LcpElementLocatorStat& lcp_element_locator_stat) {
  if (lcp_element_locator_stat.other_bucket_frequency() < 0.0) {
    return false;
  }
  for (const auto& it :
       lcp_element_locator_stat.lcp_element_locator_buckets()) {
    if (!it.has_lcp_element_locator() || !it.has_frequency() ||
        it.frequency() < 0.0) {
      return false;
    }
  }
  return true;
}

size_t GetLCPPMultipleKeyMaxPathLength() {
  return blink::features::kLCPPMultipleKeyMaxPathLength.Get();
}

bool IsKeyLengthValidForMultipleKey(const std::string& host,
                                    const std::string& first_level_path) {
  CHECK(base::FeatureList::IsEnabled(blink::features::kLCPPMultipleKey));
  // The key must not be longer than `kMaxStringLength`.
  // Note that we confirmed that url.host() is less than the limit in
  // `IsURLValidForLcpp()`.
  return host.length() + first_level_path.length() <=
         ResourcePrefetchPredictorTables::kMaxStringLength;
}

bool IsLcppMultipleKeyKeyStatEnabled() {
  return base::FeatureList::IsEnabled(blink::features::kLCPPMultipleKey) &&
         (blink::features::kLcppMultipleKeyType.Get() ==
          blink::features::LcppMultipleKeyTypes::kLcppKeyStat);
}

std::string GetLCPPDatabaseKey(const GURL& url) {
  CHECK(IsURLValidForLcpp(url));

  if (!base::FeatureList::IsEnabled(blink::features::kLCPPMultipleKey) ||
      IsLcppMultipleKeyKeyStatEnabled()) {
    return url.GetHost();
  }

  const std::string first_level_path = GetFirstLevelPath(url);
  if (!IsKeyLengthValidForMultipleKey(url.GetHost(), first_level_path)) {
    return url.GetHost();
  }
  return url.GetHost() + first_level_path;
}

// Returns LcppStat from `data` for LcppMultipleKeyKeyStat.
// This function can modify `data` to emplace new LcppStat. `data_updated` is
// true on the case and the caller should update the stored data.
// This can return nullptr based on the FrequencyStatData of `data`.
LcppStat* TryToGetLcppStatForKeyStat(const LoadingPredictorConfig& config,
                                     const GURL& url,
                                     LcppData& data,
                                     bool& data_updated) {
  CHECK(IsLcppMultipleKeyKeyStatEnabled());

  const std::string first_level_path = GetFirstLevelPath(url);
  if (first_level_path.empty() ||
      !IsKeyLengthValidForMultipleKey(url.GetHost(), first_level_path)) {
    return data.mutable_lcpp_stat();
  }

  LcppKeyStat& key_stat = *data.mutable_lcpp_key_stat();
  // Since UpdateLcppStringFrequencyStatData modifies a part of `data`,
  // caller should update the stored data if the function is called.
  data_updated = true;
  return UpdateFrequencyStatAndTryGetEntry(
      config.lcpp_multiple_key_histogram_sliding_window_size,
      config.lcpp_multiple_key_max_histogram_buckets, first_level_path,
      *key_stat.mutable_key_frequency_stat(),
      *key_stat.mutable_lcpp_stat_map());
}

bool EnsureTable(sql::Database* db, const std::string_view& table_name) {
  return (db->DoesTableExist(table_name) ||
          db->Execute(base::StringPrintf(kCreateProtoTableStatementTemplate,
                                         std::string(table_name).c_str())));
}

bool IsInitiatorOriginEnabled() {
  return base::FeatureList::IsEnabled(blink::features::kLCPPInitiatorOrigin);
}

void DeleteTables(std::unique_ptr<LcppDataMap::DataTable> data_table,
                  std::unique_ptr<LcppDataMap::OriginTable> origin_table) {
  if (IsInitiatorOriginEnabled()) {
    origin_table.reset();
  }
  data_table.reset();
}

}  // namespace

std::optional<blink::mojom::LCPCriticalPathPredictorNavigationTimeHint>
ConvertLcppStatToLCPCriticalPathPredictorNavigationTimeHint(
    const LcppStat& lcpp_stat) {
  const auto& buckets =
      lcpp_stat.lcp_element_locator_stat().lcp_element_locator_buckets();
  if (buckets.empty()) {
    return std::nullopt;
  }
  std::vector<std::pair<double, std::string>> by_frequency;
  by_frequency.reserve(buckets.size());
  for (const auto& bucket : buckets) {
    by_frequency.emplace_back(bucket.frequency(), bucket.lcp_element_locator());
  }
  // Higher frequency goes first.
  std::sort(by_frequency.rbegin(), by_frequency.rend());

  std::vector<std::string> locators;
  locators.reserve(by_frequency.size());
  for (auto& [frequency, locator] : by_frequency) {
    locators.push_back(std::move(locator));
  }
  return blink::mojom::LCPCriticalPathPredictorNavigationTimeHint(
      std::move(locators));
}

void UpdateLcppStringFrequencyStatData(
    size_t sliding_window_size,
    size_t max_histogram_buckets,
    const std::string& new_entry,
    LcppStringFrequencyStatData& lcpp_stat_data,
    std::optional<std::string>& dropped_entry) {
  dropped_entry = std::nullopt;
  LcppFrequencyStatDataUpdater updater =
      LcppFrequencyStatDataUpdater::FromLcppStringFrequencyStatData(
          sliding_window_size, max_histogram_buckets, lcpp_stat_data);
  updater.Update(new_entry);
  lcpp_stat_data = updater.ToLcppStringFrequencyStatData();
  if (auto dropped_entries = updater.dropped_entries();
      !dropped_entries.empty()) {
    CHECK_EQ(dropped_entries.size(), 1U);
    dropped_entry = dropped_entries.back();
  }
}

bool IsValidLcppStat(const LcppStat& lcpp_stat) {
  return IsValidLcpElementLocatorHistogram(
      lcpp_stat.lcp_element_locator_stat());
}

bool IsURLValidForLcpp(const GURL& url) {
  return url.is_valid() && !url.GetHost().empty() && !net::IsLocalhost(url) &&
         url.SchemeIsHTTPOrHTTPS() &&
         url.GetHost().size() <=
             ResourcePrefetchPredictorTables::kMaxStringLength;
}

// TODO(crbug.com/380105415): Remove this kill switch after we confirmed that
// this works fine.
BASE_FEATURE(kMultipleLcppKeyInitiatorOriginFix,
             base::FEATURE_ENABLED_BY_DEFAULT);

bool IsValidInitiatorOrigin(const url::Origin& initiator_origin) {
  static const bool kMultipleLcppKeyInitiatorOriginFixEnabled =
      base::FeatureList::IsEnabled(kMultipleLcppKeyInitiatorOriginFix);
  if (kMultipleLcppKeyInitiatorOriginFixEnabled) {
    GURL url = initiator_origin.GetURL();
    return !initiator_origin.opaque() && url.is_valid() &&
           !initiator_origin.host().empty() && !net::IsLocalhost(url) &&
           url.SchemeIsHTTPOrHTTPS() &&
           initiator_origin.host().size() <=
               ResourcePrefetchPredictorTables::kMaxStringLength;
  } else {
    return initiator_origin.host().size() <=
           ResourcePrefetchPredictorTables::kMaxStringLength;
  }
}

std::string GetFirstLevelPath(const GURL& url) {
  CHECK(IsURLValidForLcpp(url));

  const std::string path = url.GetPath();
  if (path.length() < 2) {  // path == "/"
    return std::string();
  }
  // Say path is "/foo/baz", find second '/' to cut out the first level path
  // "/foo".
  const size_t max_path_length = GetLCPPMultipleKeyMaxPathLength();
  // Say `max_path_length` is 6, create a string view "/abcdef". If 'f' is
  // slash, "/abcde" is the first level path but if 'f' is not, the path is
  // longer than `max_path_length`.
  std::string_view path_view(path.data(),
                             std::min(path.length(), max_path_length + 1));
  const size_t second_slash_pos = path_view.find('/', 1);
  size_t first_level_path_length;
  if (second_slash_pos == std::string::npos) {
    if (url.ExtractFileName().find('.') != std::string::npos ||
        path_view.length() == max_path_length + 1) {
      // Assume having a file extension is a file and
      // path should not be a file name nor exceed the length limit
      return std::string();
    }
    first_level_path_length = path_view.length();
  } else {
    first_level_path_length = second_slash_pos;
  }
  return url.GetPath().substr(0, first_level_path_length);
}

LcppDataMap::LcppDataMap(scoped_refptr<sqlite_proto::TableManager> manager,
                         const LoadingPredictorConfig& config)
    : manager_(manager),
      config_(config),
      data_table_(std::make_unique<DataTable>(std::string(kLcppTableName))),
      data_map_(std::make_unique<DataMap>(
          manager,
          data_table_.get(),
          config.max_hosts_to_track_for_lcpp,
          base::Seconds(config.flush_data_to_disk_delay_seconds))) {
  if (IsInitiatorOriginEnabled()) {
    origin_table_ = std::make_unique<OriginTable>(
        std::string(kLcppTableNameInitiatorOrigin));
    origin_map_ = std::make_unique<OriginMap>(
        manager, origin_table_.get(), config.max_hosts_to_track_for_lcpp,
        base::Seconds(config.flush_data_to_disk_delay_seconds));
  }
}

LcppDataMap::~LcppDataMap() {
  // sqlite_proto::KeyValueTable<LcppData> should be deleted on DB thread.
  // See components/sqlite_proto/key_value_data.h for detail.
  manager_->GetTaskRunner()->PostTask(
      FROM_HERE, base::BindOnce(&DeleteTables, std::move(data_table_),
                                std::move(origin_table_)));
}

void LcppDataMap::InitializeOnDBSequence() {
  data_map_->InitializeOnDBSequence();
  if (IsInitiatorOriginEnabled()) {
    origin_map_->InitializeOnDBSequence();
    for (const auto& it : origin_map_->GetAllCached()) {
      const std::string& key = it.first;
      LcppOrigin lcpp_origin = it.second;
      const bool is_canonicalized = CanonicalizeFrequencyData(
          config_.lcpp_initiator_origin_max_histogram_buckets,
          *lcpp_origin.mutable_key_frequency_stat(),
          *lcpp_origin.mutable_origin_data_map());
      if (is_canonicalized) {
        needs_update_on_initialize_[key] = std::move(lcpp_origin);
      }
    }
  }
}

void LcppDataMap::InitializeAfterDBInitialization() {
  if (IsInitiatorOriginEnabled()) {
    for (const auto& it : needs_update_on_initialize_) {
      origin_map_->UpdateData(it.first, it.second);
    }
  }
  initialized_ = true;
}

// Record LCP element locators after a page has finished loading and LCP has
// been determined.
bool LcppDataMap::LearnLcpp(const std::optional<url::Origin>& initiator_origin,
                            const GURL& url,
                            const std::string& lcp_element_locator) {
  TRACE_EVENT("navigation", "LcppDataMap::LearnLcpp");
  CHECK(initialized_);
  if (!IsURLValidForLcpp(url)) {
    return false;
  }
  const std::string key = GetLCPPDatabaseKey(url);
  LcppData* lcpp_data;
  LcppData lcpp_data_body;
  LcppOrigin lcpp_origin;
  const bool use_origin_map = IsInitiatorOriginEnabled() && initiator_origin;
  if (use_origin_map) {
    if (!IsValidInitiatorOrigin(*initiator_origin)) {
      return false;
    }
    origin_map_->TryGetData(key, &lcpp_origin);
    lcpp_origin.set_last_visit_time(
        base::Time::Now().ToDeltaSinceWindowsEpoch().InMicroseconds());
    lcpp_data = UpdateFrequencyStatAndTryGetEntry(
        config_.lcpp_initiator_origin_histogram_sliding_window_size,
        config_.lcpp_initiator_origin_max_histogram_buckets,
        initiator_origin->host(), *lcpp_origin.mutable_key_frequency_stat(),
        *lcpp_origin.mutable_origin_data_map());
    if (!lcpp_data) {
      origin_map_->UpdateData(key, lcpp_origin);
      return false;
    }
  } else {
    bool exists = data_map_->TryGetData(key, &lcpp_data_body);
    lcpp_data_body.set_last_visit_time(
        base::Time::Now().ToDeltaSinceWindowsEpoch().InMicroseconds());

    if (!exists) {
      lcpp_data_body.set_host(key);
    }
    lcpp_data = &lcpp_data_body;
  }
  CHECK(lcpp_data);

  if (!IsLcppMultipleKeyKeyStatEnabled()) {
    lcpp_data->mutable_lcpp_key_stat()->Clear();
  }

  bool data_updated = false;
  LcppStat* lcpp_stat =
      IsLcppMultipleKeyKeyStatEnabled()
          ? TryToGetLcppStatForKeyStat(config_, url, *lcpp_data, data_updated)
          : lcpp_data->mutable_lcpp_stat();
  if (lcpp_stat) {
    if (!IsValidLcppStat(*lcpp_stat)) {
      lcpp_stat->Clear();
      base::UmaHistogramBoolean("LoadingPredictor.LcppStatCorruptedAtLearnTime",
                                true);
    }
    data_updated |= RecordLcpElementLocator(lcp_element_locator, *lcpp_stat);
    DCHECK(IsValidLcppStat(*lcpp_stat));
  }
  if (use_origin_map) {
    // `origin_map` needs always update due to updating the frequency stat.
    origin_map_->UpdateData(key, lcpp_origin);
  } else {
    if (data_updated) {
      data_map_->UpdateData(key, *lcpp_data);
    }
  }

  return data_updated;
}

// Returns LcppStat for the `url`, or std::nullopt on failure.
std::optional<LcppStat> LcppDataMap::GetLcppStat(
    const std::optional<url::Origin>& initiator_origin,
    const GURL& url) const {
  TRACE_EVENT("navigation", "LcppDataMap::GetLcppStat");
  CHECK(initialized_);
  if (!IsURLValidForLcpp(url)) {
    return std::nullopt;
  }
  const std::string key = GetLCPPDatabaseKey(url);

  const LcppData* lcpp_data;
  LcppData lcpp_data_body;
  LcppOrigin lcpp_origin;
  const bool use_origin_map = IsInitiatorOriginEnabled() && initiator_origin;
  if (use_origin_map) {
    if (!IsValidInitiatorOrigin(*initiator_origin)) {
      return std::nullopt;
    }
    if (!origin_map_->TryGetData(key, &lcpp_origin)) {
      return std::nullopt;
    }
    const auto& origin_data_map = lcpp_origin.origin_data_map();
    auto it = origin_data_map.find(initiator_origin->host());
    if (it == origin_data_map.end()) {
      return std::nullopt;
    }
    lcpp_data = &it->second;
  } else {
    if (!data_map_->TryGetData(key, &lcpp_data_body)) {
      return std::nullopt;
    }
    lcpp_data = &lcpp_data_body;
  }
  CHECK(lcpp_data);

  if (IsLcppMultipleKeyKeyStatEnabled()) {
    const std::string first_level_path = GetFirstLevelPath(url);
    if (first_level_path.empty() ||
        !IsKeyLengthValidForMultipleKey(url.GetHost(), first_level_path)) {
      return lcpp_data->lcpp_stat();
    }
    const auto& lcpp_stat_map = lcpp_data->lcpp_key_stat().lcpp_stat_map();
    if (auto flp_stat = lcpp_stat_map.find(first_level_path);
        flp_stat != lcpp_stat_map.end()) {
      return flp_stat->second;
    }
    return std::nullopt;
  }
  return lcpp_data->lcpp_stat();
}

void LcppDataMap::DeleteUrls(const std::vector<GURL>& urls) {
  std::vector<std::string> keys_to_delete;
  std::vector<std::string> hosts_to_delete;
  for (const GURL& url : urls) {
    if (!IsURLValidForLcpp(url)) {
      continue;
    }

    const std::string key = GetLCPPDatabaseKey(url);
    keys_to_delete.emplace_back(key);
    if (IsInitiatorOriginEnabled()) {
      hosts_to_delete.push_back(url::Origin::Create(url).host());
    }
  }
  data_map_->DeleteData(keys_to_delete);
  if (IsInitiatorOriginEnabled()) {
    origin_map_->DeleteData(keys_to_delete);
    // Delete LcppOrigin which `origin_data_map` has hosts in `host_to_delete`.
    std::map<std::string, LcppOrigin> needs_update;
    for (auto& key_value : origin_map_->GetAllCached()) {
      LcppOrigin lcpp_origin = key_value.second;
      bool updated = false;
      for (const auto& host : hosts_to_delete) {
        auto& origin_data_map = *lcpp_origin.mutable_origin_data_map();
        bool origin_found = false;
        if (auto it = origin_data_map.find(host); it != origin_data_map.end()) {
          origin_data_map.erase(it);
          updated = true;
          origin_found = true;
        }
        auto& main_buckets =
            *lcpp_origin.mutable_key_frequency_stat()->mutable_main_buckets();
        bool bucket_found = false;
        if (auto it = main_buckets.find(host); it != main_buckets.end()) {
          main_buckets.erase(it);
          bucket_found = true;
        }
        if (origin_found != bucket_found) {
          LOG(ERROR) << "LcppOrigin for " << key_value.first << " is corrupted";
        }
      }
      if (updated) {
        needs_update[key_value.first] = lcpp_origin;
      }
    }
    for (const auto& it : needs_update) {
      origin_map_->UpdateData(it.first, it.second);
    }
    // The user asked for this deletion: do not wait for the timer.
    origin_map_->FlushDataToDisk();
  }
}

void LcppDataMap::DeleteAllData() {
  data_map_->DeleteAllData();
  if (IsInitiatorOriginEnabled()) {
    origin_map_->DeleteAllData();
  }
}

bool LcppDataMap::CreateOrClearTablesIfNecessary(sql::Database* db) {
  const bool result = EnsureTable(db, kLcppTableName);
  if (IsInitiatorOriginEnabled()) {
    return result && EnsureTable(db, kLcppTableNameInitiatorOrigin);
  }
  return result && db->Execute(base::StringPrintf(
                       "DROP TABLE IF EXISTS %s",
                       std::string(kLcppTableNameInitiatorOrigin).c_str()));
}

}  // namespace predictors
