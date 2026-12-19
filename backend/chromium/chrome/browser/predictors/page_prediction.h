// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PREDICTORS_PAGE_PREDICTION_H_
#define CHROME_BROWSER_PREDICTORS_PAGE_PREDICTION_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "chrome/browser/predictors/lcp_critical_path_predictor/lcp_critical_path_predictor_util.h"
#include "chrome/common/predictor_paint.mojom-forward.h"
#include "services/network/public/mojom/fetch_api.mojom.h"
#include "third_party/blink/public/mojom/lcp_critical_path_predictor/lcp_critical_path_predictor.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace content {
class Page;
class NavigationHandle;
}  // namespace content

namespace predictors {
class LoadingPredictor;
class ResourcePrefetchPredictor;
}  // namespace predictors

namespace internal {

// Expose metrics for tests.
extern const char kHistogramLCPPFirstContentfulPaint[];
extern const char kHistogramLCPPLargestContentfulPaint[];
extern const char kHistogramLCPPPredictResult[];
extern const char kHistogramLCPPPredictSuccessLCPTiming[];
extern const char kHistogramLCPPPredictHitIndex[];
extern const char kHistogramLCPPActualLCPIndex[];
extern const char kHistogramLCPPActualLCPIsImage[];
extern const char kHistogramLCPPSubresourceCountPrecision[];
extern const char kHistogramLCPPSubresourceCountRecall[];
extern const char kHistogramLCPPSubresourceCountSameSiteRatio[];
extern const char kHistogramLCPPSubresourceCountType[];
extern const char kHistogramLCPPImageLoadingPriorityFrequencyOfActualPositive[];
extern const char kHistogramLCPPImageLoadingPriorityFrequencyOfActualNegative[];
extern const char
    kHistogramLCPPImageLoadingPriorityConfidenceOfActualPositive[];
extern const char
    kHistogramLCPPImageLoadingPriorityConfidenceOfActualNegative[];
extern const char kHistogramLCPPSubresourceFrequencyOfActualPositive[];
extern const char kHistogramLCPPSubresourceFrequencyOfActualNegative[];
extern const char kHistogramLCPPSubresourceConfidenceOfActualPositive[];
extern const char kHistogramLCPPSubresourceConfidenceOfActualNegative[];
extern const char kHistogramLCPPSubresourceFrequencyOfActualPositiveSameSite[];
extern const char kHistogramLCPPSubresourceFrequencyOfActualNegativeSameSite[];
extern const char kHistogramLCPPSubresourceConfidenceOfActualPositiveSameSite[];
extern const char kHistogramLCPPSubresourceConfidenceOfActualNegativeSameSite[];
extern const char kHistogramLCPPSubresourceFrequencyOfActualPositiveCrossSite[];
extern const char kHistogramLCPPSubresourceFrequencyOfActualNegativeCrossSite[];
extern const char
    kHistogramLCPPSubresourceConfidenceOfActualPositiveCrossSite[];
extern const char
    kHistogramLCPPSubresourceConfidenceOfActualNegativeCrossSite[];

// These values are persisted to logs. Entries should not be renumbered and
// numeric values should never be reused.
enum class LCPPPredictResult {
  kSuccess = 0,
  // Prediction failed. No learned locator hit the actual LCP.
  kFailureNoHit = 1,
  // Below three failures are false positive cases.
  // The actual LCP is unrecorded one.
  kFailureActuallyUnrecordedLCP = 2,
  // The actual LCP is one with the same locator.
  kFailureActuallySameButLaterLCP = 3,
  // The actual LCP is one with another leaned locator.
  kFailureActuallySecondaryLCP = 4,
  kMaxValue = kFailureActuallySecondaryLCP,
};

// Since histogram counts only positive numbers but the indexes origin 0,
// add 1 for offset.
inline constexpr int kLCPIndexHistogramOffset = 1;

void MaybeReportConfidenceUMAsForTesting(
    const GURL& commit_url,
    const std::optional<predictors::LcppStat>& lcpp_stat_prelearn,
    const predictors::LcppDataInputs& lcpp_data_inputs);

}  // namespace internal

// Paint candidates and staged resource hints for one committed navigation.
// The browser observer finalizes the primary page once, including at BFCache
// entry. A prerender stages data until activation but never trains the model.
class PagePrediction final {
 public:
  struct Visibility {
    bool foreground = false;
    bool preconnectable = false;
    base::TimeTicks first_hidden;
  };

  PagePrediction(content::NavigationHandle& navigation,
                 base::WeakPtr<predictors::LoadingPredictor> predictor,
                 Visibility visibility);
  ~PagePrediction();

  // The document service can outlive the training window after a page swap.
  static PagePrediction* ForLcpp(content::Page& page);
  base::WeakPtr<PagePrediction> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }
  base::TimeTicks navigation_start() const { return navigation_start_; }

  void Activate(Visibility visibility);
  void Hide(base::TimeTicks now);
  void Update(const chrome::mojom::PredictorPaintTiming& timing,
              bool main_frame,
              base::TimeDelta offset);
  void Finalize();

  void OnLcpUpdated(blink::mojom::LcpElementPtr);
  void SetLcpInfluencerScriptUrls(
      const std::vector<GURL>& lcp_influencer_scripts);
  void AddPreconnectOrigin(const url::Origin& origin);
  void SetUnusedPreloads(const std::vector<GURL>& unused_preloads);
  // Append fetched font URLs to the list to be passed to LCPP.
  void AppendFetchedFontUrl(const GURL& font_url, bool hit);
  void AppendFetchedSubresourceUrl(
      const GURL& subresource_url,
      const base::TimeDelta& subresource_load_start,
      network::mojom::RequestDestination request_destination);

  void OnLcpTimingPredictedForTesting(
      const std::optional<std::string>& element_locator);

 private:
  struct Candidate {
    uint64_t size = 0;
    base::TimeDelta time;

    // Prefer a larger element, then the first presentation. A zero time
    // represents an image that has not yet been presented.
    Candidate Merge(Candidate other) const;
  };

  base::TimeDelta Corrected(base::TimeDelta time) const;
  void ReportPaint();
  predictors::ResourcePrefetchPredictor* GetPredictor();
  base::WeakPtr<predictors::LoadingPredictor> predictor_;
  const base::TimeTicks navigation_start_;
  Visibility visibility_;
  bool activated_ = false;
  std::optional<base::TimeDelta> activation_start_;
  std::optional<base::TimeDelta> first_contentful_;
  std::optional<base::TimeDelta> first_meaningful_;
  bool reported_contentful_ = false;
  bool reported_meaningful_ = false;
  base::TimeDelta first_input_ = base::TimeDelta::Max();
  Candidate main_text_, main_image_, sub_text_, sub_image_;

  void ReportUMAForTimingPredictor(
      std::optional<predictors::LcppStat> lcpp_stat_prelearn,
      base::TimeDelta lcp_timing);

  // True if the page is prerendered.
  bool is_prerender_ = false;

  // The URL of the last navigation commit.
  std::optional<GURL> commit_url_;
  std::optional<url::Origin> initiator_origin_;

  // Flipped to true iff the navigation had associated non-empty LCPP hint data.
  bool is_lcpp_hinted_navigation_ = false;

  std::optional<predictors::LcppDataInputs> lcpp_data_inputs_;

  std::optional<bool> is_lcp_element_image_;

  // Prediction result. This keeps SetLcpElementLocator's second argument.
  // `predicted_lcp_index` is predicted index of `lcp_element_locators` in
  // LCPCriticalPathPredictorNavigationTimeHint.
  // std::nullopt value means the LCP didn't hit any of `lcp_element_locators`.
  std::vector<std::optional<uint32_t>> predicted_lcp_indexes_;

  bool is_testing_ = false;

  base::WeakPtrFactory<PagePrediction> weak_factory_{this};
};

#endif  // CHROME_BROWSER_PREDICTORS_PAGE_PREDICTION_H_
