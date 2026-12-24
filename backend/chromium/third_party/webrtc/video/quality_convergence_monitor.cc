/*
 *  Copyright (c) 2024 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/quality_convergence_monitor.h"

#include <cstddef>
#include <numeric>
#include <optional>

#include "api/video/video_codec_type.h"
#include "rtc_base/checks.h"

namespace webrtc {
namespace {
// Window lengths of QP values to use when determining if refresh frames have
// reached the target quality. The combined window length is `kPastWindowLength`
// + `kRecentWindowLength`. The recent part of the window contains the most
// recent samples. Once the recent buffer reaches this length, new samples will
// pop the oldest samples in recent and move them to the past buffer. The
// average of `QP_past` must be equal to or less than the average of `QP_recent`
// to determine that target quality is reached. See the implementation in
// `AddSample()`.
constexpr size_t kRecentWindowLength = 6;
constexpr size_t kPastWindowLength = 6;

// A percentage of the codec-specific max QP value that is used to determine the
// dynamic QP threshold:
//   dynamic_qp_threshold = static_min_qp_threshold + kAlpha * max_QP
constexpr float kAlpha = 0.06;

std::optional<int> GetDynamicQpThreshold(int static_qp_threshold,
                                         VideoCodecType codec) {
  switch (codec) {
    case kVideoCodecVP8:
      return static_qp_threshold + 127 * double{kAlpha};
    case kVideoCodecVP9:
    case kVideoCodecAV1:
      return static_qp_threshold + 255 * double{kAlpha};
    case kVideoCodecGeneric:
    case kVideoCodecH264:
    case kVideoCodecH265:
      return std::nullopt;
  }
}
}  // namespace

QualityConvergenceMonitor::QualityConvergenceMonitor(int static_qp_threshold,
                                                     VideoCodecType codec)
    : static_qp_threshold_(static_qp_threshold),
      dynamic_qp_threshold_(GetDynamicQpThreshold(static_qp_threshold, codec)) {
}

// Adds the sample to the algorithms detection window and runs the following
// convergence detection algorithm to determine if the time series of QP
// values indicates that the encoded video has reached "target quality".
//
// Definitions
//
// - Let x[n] be the pixel data of a video frame.
// - Let e[n] be the encoded representation of x[n].
// - Let qp[n] be the corresponding QP value of the encoded video frame e[n].
// - x[n] is a refresh frame if x[n] = x[n-1].
// - qp_window is a list (or queue) of stored QP values, with size
//   L <= kPastWindowLength + kRecentWindowLength.
// - qp_window can be partioned into:
//     qp_past = qp_window[ 0:end-kRecentWindowLength ] and
//     qp_recent = qp_window[ -kRecentWindowLength:end ].
// - Let dynamic_qp_threshold be a maximum QP value for which convergence
//   is accepted.
//
// Algorithm
//
// For each encoded video frame e[n], take the corresponding qp[n] and do the
// following:
// 0. Check Static Threshold: if qp[n] < static_qp_threshold, return true.
// 1. Check for Refresh Frame: If x[n] is not a refresh frame:
//     - Clear Q.
//     - Return false.
// 2. Check Previous Convergence: If x[n] is a refresh frame AND true was
//    returned for x[n-1], return true.
// 3. Update QP History: Append qp[n] to qp_window. If qp_window's length
//    exceeds kPastWindowLength + kRecentWindowLength, remove the first
//    element.
// 4. Check for Sufficient Data: If L <= kRecentWindowLength, return false.
// 5. Calculate Average QP: Calculate avg(qp_past) and avg(ap_recent).
// 6. Determine Convergence: If avg(qp_past) <= dynamic_qp_threshold AND
//    avg(qp_past) <= avg(qp_recent), return true. Otherwise, return false.
//
void QualityConvergenceMonitor::AddSample(int qp, bool is_refresh_frame) {
  // Invalid QP.
  if (qp < 0) {
    qp_window_.clear();
    at_target_quality_ = false;
    return;
  }

  // 0. Check static threshold.
  if (qp <= static_qp_threshold_) {
    at_target_quality_ = true;
    return;
  }

  // 1. Check for refresh frame and if dynamic detection is disabled.
  if (!is_refresh_frame || !dynamic_qp_threshold_.has_value()) {
    qp_window_.clear();
    at_target_quality_ = false;
    return;
  }

  // 2. Check previous convergence.
  RTC_CHECK(is_refresh_frame);
  if (at_target_quality_) {
    // No need to update state.
    return;
  }

  // 3. Update QP history.
  qp_window_.push_back(qp);
  if (qp_window_.size() > kRecentWindowLength + kPastWindowLength) {
    qp_window_.pop_front();
  }

  // 4. Check for sufficient data.
  if (qp_window_.size() <= kRecentWindowLength) {
    // No need to update state.
    RTC_CHECK(at_target_quality_ == false);
    return;
  }

  // 5. Calculate average QP.
  float qp_past_average =
      std::accumulate(qp_window_.begin(),
                      qp_window_.end() - kRecentWindowLength, 0.0) /
      (qp_window_.size() - kRecentWindowLength);
  float qp_recent_average =
      std::accumulate(qp_window_.end() - kRecentWindowLength, qp_window_.end(),
                      0.0) /
      kRecentWindowLength;
  // 6. Determine convergence.
  if (qp_past_average <= *dynamic_qp_threshold_ &&
      qp_past_average <= qp_recent_average) {
    at_target_quality_ = true;
  }
}

bool QualityConvergenceMonitor::AtTargetQuality() const {
  return at_target_quality_;
}

}  // namespace webrtc
