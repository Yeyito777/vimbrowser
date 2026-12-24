// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PREDICTORS_PAGE_PREDICTION_H_
#define CHROME_BROWSER_PREDICTORS_PAGE_PREDICTION_H_

#include <cstdint>
#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "chrome/common/predictor_paint.mojom-forward.h"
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

// Paint candidates and the locator to learn for one committed navigation.
// The browser observer finalizes the primary page once, including at BFCache
// entry.
class PagePrediction final {
 public:
  struct Visibility {
    bool foreground = false;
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

  void Hide(base::TimeTicks now);
  void Update(const chrome::mojom::PredictorPaintTiming& timing,
              bool main_frame,
              base::TimeDelta offset);
  void Finalize();

  // Keeps the locator of the latest LCP candidate that is an image.
  void OnLcpImageUpdated(std::string locator);

 private:
  struct Candidate {
    uint64_t size = 0;
    base::TimeDelta time;

    // Prefer a larger element, then the first presentation. A zero time
    // represents an image that has not yet been presented.
    Candidate Merge(Candidate other) const;
  };

  predictors::ResourcePrefetchPredictor* GetPredictor();
  base::WeakPtr<predictors::LoadingPredictor> predictor_;
  const base::TimeTicks navigation_start_;
  Visibility visibility_;
  std::optional<base::TimeDelta> first_contentful_;
  bool reported_contentful_ = false;
  base::TimeDelta first_input_ = base::TimeDelta::Max();
  Candidate main_text_, main_image_, sub_text_, sub_image_;

  // The URL of the last navigation commit.
  std::optional<GURL> commit_url_;
  std::optional<url::Origin> initiator_origin_;

  // Flipped to true iff the navigation had associated non-empty LCPP hint data.
  bool is_lcpp_hinted_navigation_ = false;

  // Every image candidate replaces it. `Finalize` learns the last one.
  std::string lcp_element_locator_;

  base::WeakPtrFactory<PagePrediction> weak_factory_{this};
};

#endif  // CHROME_BROWSER_PREDICTORS_PAGE_PREDICTION_H_
