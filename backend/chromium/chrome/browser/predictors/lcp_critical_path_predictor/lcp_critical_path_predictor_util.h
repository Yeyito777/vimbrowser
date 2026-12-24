// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PREDICTORS_LCP_CRITICAL_PATH_PREDICTOR_LCP_CRITICAL_PATH_PREDICTOR_UTIL_H_
#define CHROME_BROWSER_PREDICTORS_LCP_CRITICAL_PATH_PREDICTOR_LCP_CRITICAL_PATH_PREDICTOR_UTIL_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "chrome/browser/predictors/lcp_critical_path_predictor/lcp_critical_path_predictor.pb.h"
#include "chrome/browser/predictors/loading_predictor_config.h"
#include "components/sqlite_proto/key_value_data.h"
#include "components/sqlite_proto/key_value_table.h"
#include "third_party/blink/public/mojom/lcp_critical_path_predictor/lcp_critical_path_predictor.mojom.h"

class GURL;

namespace url {
class Origin;
}  // namespace url

namespace predictors {
namespace lcpp {
struct LastVisitTimeCompare {
  template <typename T>
  bool operator()(const T& lhs, const T& rhs) const {
    return lhs.last_visit_time() < rhs.last_visit_time();
  }
};

}  // namespace lcpp

// Converts LcppStat to LCPCriticalPathPredictorNavigationTimeHint
// so that it can be passed to the renderer via the navigation handle. The most
// frequent locator comes first. Returns nullopt if there is none.
std::optional<blink::mojom::LCPCriticalPathPredictorNavigationTimeHint>
ConvertLcppStatToLCPCriticalPathPredictorNavigationTimeHint(
    const LcppStat& data);

// Update `lcpp_stat_data` adding `new_entry` with `sliding_window_size` and
// `max_histogram_buckets` parameters by the top-k algorithm.
// See lcp_critical_path_predictor_util.cc for detail.
// `dropped_entry` is assigned if this updating dropped an existing entry.
void UpdateLcppStringFrequencyStatData(
    size_t sliding_window_size,
    size_t max_histogram_buckets,
    const std::string& new_entry,
    LcppStringFrequencyStatData& lcpp_stat_data,
    std::optional<std::string>& dropped_entry);

// Update `lcpp_stat_data` adding `new_entry` with `sliding_window_size` and
// `max_histogram_buckets` parameters by the top-k algorithm while
// keeping `map` have same keys in `lcpp_stat_data`.
// See lcp_critical_path_predictor_util.cc for detail.
template <typename T>
T* UpdateFrequencyStatAndTryGetEntry(
    size_t sliding_window_size,
    size_t max_histogram_buckets,
    const std::string& new_entry,
    LcppStringFrequencyStatData& frequency_stat,
    google::protobuf::Map<std::string, T>& map) {
  std::optional<std::string> dropped_entry;
  UpdateLcppStringFrequencyStatData(sliding_window_size, max_histogram_buckets,
                                    new_entry, frequency_stat, dropped_entry);
  // Since UpdateLcppStringFrequencyStatData modifies a part of `data`,
  // caller should update the stored data if the function is called.
  if (dropped_entry) {
    if (*dropped_entry == new_entry) {
      // This means `frequency_stat` is already full of well-used other
      // first-level-path entries.
      // However since the frequency map is updated, we need to update
      // root `data` too via `data_updated` flag.
      return nullptr;
    } else {
      map.erase(*dropped_entry);
    }
  }
  return &(map[new_entry]);
}

// Aligns `frequency_stat` elements and `map` elements.
// Clears both if `frequency_stat` has invalid parameters too.
template <typename T>
bool CanonicalizeFrequencyData(size_t max_histogram_buckets,
                               LcppStringFrequencyStatData& frequency_stat,
                               google::protobuf::Map<std::string, T>& map) {
  bool is_canonicalized = false;
  auto* frequency_main_buckets = frequency_stat.mutable_main_buckets();
  std::vector<std::string> remove_from_map;
  for (const auto& it : map) {
    if (auto pos = frequency_main_buckets->find(it.first);
        pos == frequency_main_buckets->end()) {
      remove_from_map.push_back(it.first);
    }
  }
  for (std::string& str : remove_from_map) {
    map.erase(str);
  }
  is_canonicalized |= !remove_from_map.empty();

  std::vector<std::string> remove_from_frequency_stat;
  for (const auto& it : *frequency_main_buckets) {
    if (auto pos = map.find(it.first); pos == map.end()) {
      remove_from_frequency_stat.push_back(it.first);
    }
  }
  for (std::string& str : remove_from_frequency_stat) {
    frequency_main_buckets->erase(str);
  }
  is_canonicalized |= !remove_from_frequency_stat.empty();
  CHECK_EQ(frequency_main_buckets->size(), map.size());

  if (frequency_stat.other_bucket_frequency() < 0 ||
      frequency_stat.main_buckets().size() > max_histogram_buckets) {
    frequency_stat.Clear();
    map.clear();
    is_canonicalized = true;
  }
  return is_canonicalized;
}

// Returns true if the LcppData is valid. i.e. looks not corrupted.
// Otherwise, data might be corrupted.
bool IsValidLcppStat(const LcppStat& lcpp_stat);

// Returns true if the url is valid for learning.
bool IsURLValidForLcpp(const GURL& url);

// Returns the first level path of the url. The url should be true for
// the above IsURLValidForLcpp(url).
// This function can return empty string if the URL doesn't have
// the first level path or it length exceeds kLCPPMultipleKeyMaxPathLength.
std::string GetFirstLevelPath(const GURL& url);

class LcppDataMap {
 public:
  using DataTable = sqlite_proto::KeyValueTable<LcppData>;
  using DataMap =
      sqlite_proto::KeyValueData<LcppData, lcpp::LastVisitTimeCompare>;
  using OriginTable = sqlite_proto::KeyValueTable<LcppOrigin>;
  using OriginMap =
      sqlite_proto::KeyValueData<LcppOrigin, lcpp::LastVisitTimeCompare>;

  LcppDataMap(scoped_refptr<sqlite_proto::TableManager> manager,
              const LoadingPredictorConfig& config);
  ~LcppDataMap();
  LcppDataMap(const LcppDataMap&) = delete;

  static bool CreateOrClearTablesIfNecessary(sql::Database* db);

  void InitializeOnDBSequence();
  void InitializeAfterDBInitialization();

  // Record the locator of the last LCP image after a page has finished loading
  // and LCP has been determined.
  // Returns true if it was updated.
  bool LearnLcpp(const std::optional<url::Origin>& initiator_origin,
                 const GURL& url,
                 const std::string& lcp_element_locator);

  // Returns LcppStat for the `url`, or std::nullopt on failure.
  std::optional<LcppStat> GetLcppStat(
      const std::optional<url::Origin>& initiator_origin,
      const GURL& url) const;

  void DeleteUrls(const std::vector<GURL>& urls);

  void DeleteAllData();

 private:
  scoped_refptr<sqlite_proto::TableManager> manager_;
  const LoadingPredictorConfig config_;
  std::unique_ptr<DataTable> data_table_;
  std::unique_ptr<DataMap> data_map_;
  std::unique_ptr<OriginTable> origin_table_;
  std::unique_ptr<OriginMap> origin_map_;
  // This member is accessed from both the db thread (InitializeOnDBSequence)
  // and the UI thread (ResourcePrefetchPredictor::CreateCaches ->
  // InitializeAfterDBInitialize).
  // This is accessed from each thread only once and the order is guaranteed.
  // TODO(crbug.com/353548219): Consider more better structure.
  std::map<std::string, LcppOrigin> needs_update_on_initialize_;
  bool initialized_ = false;
};

}  // namespace predictors

#endif  // CHROME_BROWSER_PREDICTORS_LCP_CRITICAL_PATH_PREDICTOR_LCP_CRITICAL_PATH_PREDICTOR_UTIL_H_
