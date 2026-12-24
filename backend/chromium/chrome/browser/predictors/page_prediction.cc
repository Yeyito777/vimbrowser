// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/predictors/page_prediction.h"

#include <utility>

#include "base/metrics/histogram_functions.h"
#include "chrome/browser/predictors/lcp_critical_path_predictor/lcp_critical_path_predictor_util.h"
#include "chrome/browser/predictors/loading_predictor.h"
#include "chrome/browser/predictors/resource_prefetch_predictor.h"
#include "chrome/common/predictor_paint.mojom.h"
#include "content/public/browser/navigation_handle.h"

namespace {

void RecordPaintTime(const char* name, base::TimeDelta time) {
  base::UmaHistogramCustomTimes(name, time, base::Milliseconds(10),
                                base::Minutes(10), 100);
}

}  // namespace

PagePrediction::PagePrediction(
    content::NavigationHandle& navigation,
    base::WeakPtr<predictors::LoadingPredictor> predictor,
    Visibility visibility)
    : predictor_(std::move(predictor)),
      navigation_start_(navigation.NavigationStart()),
      visibility_(visibility) {
  if (!predictors::IsURLValidForLcpp(navigation.GetURL())) {
    return;
  }
  commit_url_ = navigation.GetURL();
  initiator_origin_ = navigation.GetInitiatorOrigin();
  const auto& hint = navigation.GetLCPPNavigationHint();
  is_lcpp_hinted_navigation_ = hint && !hint->lcp_element_locators.empty();
}

PagePrediction::~PagePrediction() = default;

predictors::ResourcePrefetchPredictor* PagePrediction::GetPredictor() {
  return predictor_ && !predictor_->WasShutdown()
             ? predictor_->resource_prefetch_predictor()
             : nullptr;
}

PagePrediction::Candidate PagePrediction::Candidate::Merge(
    Candidate other) const {
  if (size != other.size) {
    return size > other.size ? *this : other;
  }
  return !time.is_zero() && (other.time.is_zero() || time < other.time) ? *this
                                                                        : other;
}

void PagePrediction::Hide(base::TimeTicks now) {
  if (visibility_.first_hidden.is_null()) {
    visibility_.first_hidden = now;
  }
}

void PagePrediction::Update(const chrome::mojom::PredictorPaintTiming& timing,
                            bool main_frame,
                            base::TimeDelta offset) {
  if (timing.first_contentful) {
    const auto time = offset + *timing.first_contentful;
    if (!first_contentful_ || time < *first_contentful_) {
      first_contentful_ = time;
    }
  }
  if (first_contentful_ && !reported_contentful_) {
    reported_contentful_ = true;
    if (is_lcpp_hinted_navigation_) {
      RecordPaintTime(
          "PageLoad.Clients.LCPP.PaintTiming.NavigationToFirstContentfulPaint",
          *first_contentful_);
    }
  }
  if (!commit_url_) {
    return;
  }

  // Frames have independent message pipes. An earlier input may invalidate
  // a paint already received from another frame.
  auto valid = [this](base::TimeDelta time) {
    return time.is_zero() ? first_input_.is_max() : time < first_input_;
  };
  if (timing.first_input_or_scroll &&
      offset + *timing.first_input_or_scroll < first_input_) {
    first_input_ = offset + *timing.first_input_or_scroll;
    for (Candidate* candidate :
         {&main_text_, &main_image_, &sub_text_, &sub_image_}) {
      if (!valid(candidate->time)) {
        *candidate = {};
      }
    }
  }

  // Main-frame reports are snapshots. For subframes retain the best
  // candidate seen across all committed child documents.
  auto update = [&](Candidate& main, Candidate& sub, uint64_t size,
                    base::TimeDelta time) {
    if (!time.is_zero()) {
      time += offset;
    }
    if (valid(time)) {
      Candidate candidate{size, time};
      if (main_frame) {
        main = candidate;
      } else {
        sub = sub.Merge(candidate);
      }
    }
  };
  update(main_text_, sub_text_, timing.text_size, timing.largest_text);
  update(main_image_, sub_image_, timing.image_size, timing.largest_image);
}

void PagePrediction::Finalize() {
  const auto lcp =
      main_text_.Merge(main_image_).Merge(sub_text_.Merge(sub_image_));
  if (!commit_url_ || !lcp.size || lcp.time.is_zero() ||
      !visibility_.foreground ||
      (!visibility_.first_hidden.is_null() &&
       lcp.time > visibility_.first_hidden - navigation_start_)) {
    return;
  }
  if (!lcp_element_locator_.empty()) {
    if (predictors::ResourcePrefetchPredictor* predictor = GetPredictor()) {
      predictor->LearnLcpp(initiator_origin_, *commit_url_,
                           lcp_element_locator_);
    }
  }
  if (is_lcpp_hinted_navigation_) {
    RecordPaintTime(
        "PageLoad.Clients.LCPP.PaintTiming.NavigationToLargestContentfulPaint",
        lcp.time);
  }
}

void PagePrediction::OnLcpImageUpdated(std::string locator) {
  lcp_element_locator_ = std::move(locator);
}
