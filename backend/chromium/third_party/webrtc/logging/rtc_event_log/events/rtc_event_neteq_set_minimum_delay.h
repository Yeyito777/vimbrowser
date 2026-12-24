/*
 *  Copyright (c) 2022 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef LOGGING_RTC_EVENT_LOG_EVENTS_RTC_EVENT_NETEQ_SET_MINIMUM_DELAY_H_
#define LOGGING_RTC_EVENT_LOG_EVENTS_RTC_EVENT_NETEQ_SET_MINIMUM_DELAY_H_

#include <stdint.h>

#include "api/rtc_event_log/rtc_event.h"

namespace webrtc {

class RtcEventNetEqSetMinimumDelay final : public RtcEvent {
 public:
  static constexpr Type kType = Type::NetEqSetMinimumDelay;

  explicit RtcEventNetEqSetMinimumDelay(uint32_t remote_ssrc, int delay_ms);
  ~RtcEventNetEqSetMinimumDelay() override;

  Type GetType() const override { return kType; }
  bool IsConfigEvent() const override { return false; }
  uint32_t remote_ssrc() const { return remote_ssrc_; }
  int minimum_delay_ms() const { return minimum_delay_ms_; }

 private:
  uint32_t remote_ssrc_;
  int minimum_delay_ms_;
};

}  // namespace webrtc
#endif  // LOGGING_RTC_EVENT_LOG_EVENTS_RTC_EVENT_NETEQ_SET_MINIMUM_DELAY_H_
