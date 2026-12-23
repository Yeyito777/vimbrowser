// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_BASE_FEATURES_H_
#define CC_BASE_FEATURES_H_

#include <string>

#include "base/feature_list.h"
#include "base/metrics/field_trial_params.h"
#include "build/build_config.h"
#include "cc/base/base_export.h"

namespace features {

// Use DMSAA instead of MSAA for rastering tiles.
CC_BASE_EXPORT BASE_DECLARE_FEATURE(kUseDMSAAForTiles);

constexpr static int kDefaultInterestAreaSizeInPixels = 3000;

// When enabled, the CC tree priority will be switched to
// NEW_CONTENT_TAKES_PRIORITY during long scroll that cause checkerboarding.
CC_BASE_EXPORT BASE_DECLARE_FEATURE(kNewContentForCheckerboardedScrolls);
// When kNewContentForCheckerboardedScrolls is enabled with this param, the tree
// priority will be changed *after* a frame is drawn with checkerboarding, and
// will remain changed until the current scroll ends.
CC_BASE_EXPORT extern const char kNewContentForCheckerboardedScrollsPerScroll[];
// When kNewContentForCheckerboardedScrolls is enabled with this param, the tree
// priority will be changed *before* a frame is drawn with checkerboarding, and
// will be reset at the first frame that is painted without checkerboarding.
CC_BASE_EXPORT extern const char kNewContentForCheckerboardedScrollsPerFrame[];
CC_BASE_EXPORT extern const base::FeatureParam<std::string>
    kNewContentForCheckerboardedScrollsParam;

// On devices with a high refresh rate, whether to throttle main (not impl)
// frame production to 60Hz.
CC_BASE_EXPORT BASE_DECLARE_FEATURE(kThrottleMainFrameTo60Hz);

// We only want to test the feature value if the client satisfies an eligibility
// criteria, as testing the value enters the client into an experimental group,
// and we only want the groups (including control) to only contain eligibilie
// clients. This is also used for other feature that want to select from the
// samt pool.
CC_BASE_EXPORT bool IsEligibleForThrottleMainFrameTo60Hz();
CC_BASE_EXPORT void SetIsEligibleForThrottleMainFrameTo60Hz(bool is_eligible);

// When enabled, slim will receive CompositorFrameSink messages directly without
// the intermediate IO-thread hop.
CC_BASE_EXPORT BASE_DECLARE_FEATURE(kSlimDirectReceiverIpc);

// When enabled, the overscroll effect will display on non-root scrollers.
CC_BASE_EXPORT BASE_DECLARE_FEATURE(kOverscrollEffectOnNonRootScrollers);

// When enabled, the V4 scroll jank metric will be emitted.
CC_BASE_EXPORT BASE_DECLARE_FEATURE(kScrollJankV4Metric);
CC_BASE_EXPORT BASE_DECLARE_FEATURE_PARAM(
    double,
    kScrollJankV4MetricStabilityCorrection);
CC_BASE_EXPORT BASE_DECLARE_FEATURE_PARAM(double,
                                          kScrollJankV4MetricDiscountFactor);
CC_BASE_EXPORT BASE_DECLARE_FEATURE_PARAM(
    double,
    kScrollJankV4MetricFastScrollContinuityThreshold);
CC_BASE_EXPORT BASE_DECLARE_FEATURE_PARAM(
    double,
    kScrollJankV4MetricFlingContinuityThreshold);

// Whether the scroll jank V4 metric should handle non-damaging inputs. See
// `ScrollJankV4Frame::ScrollDamage` for the definition of non-damaging inputs
// and frames.
//
// When disabled, `ScrollJankV4Processor` will ignore non-damaging inputs
// (legacy behavior similar to the scroll jank v1 metric). See
// `ScrollJankV4FrameStage::CalculateStages()` for more details.
//
// When enabled, `ScrollJankV4Processor` will reconstruct a timeline of
// non-damaging and damaging frames for the purposes of evaluating scroll jank.
// See `ScrollJankV4Frame::CalculateTimeline()` for more details.
CC_BASE_EXPORT BASE_DECLARE_FEATURE(
    kHandleNonDamagingInputsInScrollJankV4Metric);

// `ScrollJankV4HistogramEmitter`'s histogram emission policy with regards to
// non-damaging frames and scrolls.
//
// `kEmitForAllScrolls`: all frames in ALL scrolls (regardless of damage, even
// if the scroll is completely non-damaging) count towards the UMA histograms.
//
// `kEmitForDamagingScrolls`: all frames in DAMAGING scrolls (containing at
// least one damaging frame) count towards the UMA histograms. Jank identified
// in frames in a non-damaging scroll (containing only non-damaging frames)
// won't be reported in the UMA histograms.
CC_BASE_EXPORT extern const base::FeatureParam<std::string>
    kHistogramEmissionPolicy;
CC_BASE_EXPORT extern const char kEmitForAllScrolls[];
CC_BASE_EXPORT extern const char kEmitForDamagingScrolls[];

}  // namespace features

#endif  // CC_BASE_FEATURES_H_
