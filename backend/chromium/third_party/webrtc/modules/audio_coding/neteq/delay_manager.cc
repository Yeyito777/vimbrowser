/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_coding/neteq/delay_manager.h"

#include <algorithm>

#include "api/neteq/neteq_controller.h"
#include "api/neteq/tick_timer.h"
#include "modules/audio_coding/neteq/reorder_optimizer.h"

namespace webrtc {
namespace {

constexpr int kStartDelayMs = 80;

constexpr double kQuantile = 0.95;
constexpr double kForgetFactor = 0.983;
constexpr double kStartForgetWeight = 2;
constexpr int kResampleIntervalMs = 500;
constexpr double kReorderForgetFactor = 0.9993;
constexpr int kMsPerLossPercent = 20;

}  // namespace

DelayManager::DelayManager(const TickTimer* tick_timer)
    : underrun_optimizer_(tick_timer,
                          (1 << 30) * kQuantile,
                          (1 << 15) * kForgetFactor,
                          kStartForgetWeight,
                          kResampleIntervalMs),
      reorder_optimizer_((1 << 15) * kReorderForgetFactor,
                         kMsPerLossPercent,
                         kStartForgetWeight),
      target_level_ms_(kStartDelayMs) {
  Reset();
}

void DelayManager::Update(int arrival_delay_ms,
                          bool reordered,
                          NetEqController::PacketArrivedInfo info) {
  if (!reordered) {
    underrun_optimizer_.Update(arrival_delay_ms);
  }
  target_level_ms_ =
      underrun_optimizer_.GetOptimalDelayMs().value_or(kStartDelayMs);
  reorder_optimizer_.Update(arrival_delay_ms, reordered, target_level_ms_);
  target_level_ms_ = std::max(
      target_level_ms_, reorder_optimizer_.GetOptimalDelayMs().value_or(0));
}

void DelayManager::Reset() {
  underrun_optimizer_.Reset();
  target_level_ms_ = kStartDelayMs;
  reorder_optimizer_.Reset();
}

int DelayManager::TargetDelayMs() const {
  return target_level_ms_;
}

}  // namespace webrtc
