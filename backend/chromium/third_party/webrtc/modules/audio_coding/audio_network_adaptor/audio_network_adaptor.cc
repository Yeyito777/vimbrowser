/*
 *  Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_coding/audio_network_adaptor/audio_network_adaptor.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <optional>

#include "absl/algorithm/container.h"
#include "api/array_view.h"
#include "api/rtc_event_log/rtc_event_log.h"
#include "logging/rtc_event_log/events/rtc_event_audio_network_adaptation.h"
#include "modules/audio_coding/audio_network_adaptor/include/audio_network_adaptor_config.h"
#include "rtc_base/checks.h"

namespace webrtc {

namespace {

constexpr int kMinPayloadBitrateBps = 16000;
constexpr int kEventLogMinBitrateChangeBps = 5000;
constexpr float kEventLogMinBitrateChangeFraction = 0.25;

int OverheadBps(int overhead_bytes_per_packet, int frame_length_ms) {
  return overhead_bytes_per_packet * 8 * 1000 / frame_length_ms;
}

}  // namespace

AudioNetworkAdaptor::AudioNetworkAdaptor(
    RtcEventLog& event_log,
    ArrayView<const int> encoder_frame_lengths_ms,
    int initial_frame_length_ms,
    int initial_bitrate_bps)
    : event_log_(event_log),
      encoder_frame_lengths_ms_(encoder_frame_lengths_ms.begin(),
                                encoder_frame_lengths_ms.end()),
      frame_length_ms_(initial_frame_length_ms),
      bitrate_bps_(initial_bitrate_bps) {
  RTC_CHECK(!encoder_frame_lengths_ms_.empty());
  RTC_DCHECK_GT(frame_length_ms_, 0);
  RTC_DCHECK_GT(bitrate_bps_, 0);
  absl::c_sort(encoder_frame_lengths_ms_);
}

AudioNetworkAdaptor::~AudioNetworkAdaptor() = default;

void AudioNetworkAdaptor::SetUplinkBandwidth(int uplink_bandwidth_bps) {
  uplink_bandwidth_bps_ = uplink_bandwidth_bps;
}

void AudioNetworkAdaptor::SetTargetAudioBitrate(int target_audio_bitrate_bps) {
  target_audio_bitrate_bps_ = target_audio_bitrate_bps;
}

void AudioNetworkAdaptor::SetOverhead(size_t overhead_bytes_per_packet) {
  RTC_DCHECK_GT(overhead_bytes_per_packet, 0);
  overhead_bytes_per_packet_ = static_cast<int>(overhead_bytes_per_packet);
}

AudioEncoderRuntimeConfig AudioNetworkAdaptor::GetEncoderRuntimeConfig() {
  AudioEncoderRuntimeConfig config;
  config.frame_length_ms = ChooseFrameLength();
  if (target_audio_bitrate_bps_ && overhead_bytes_per_packet_) {
    if (config.frame_length_ms) {
      frame_length_ms_ = *config.frame_length_ms;
    }
    bitrate_bps_ = std::max(
        0, *target_audio_bitrate_bps_ -
               OverheadBps(*overhead_bytes_per_packet_, frame_length_ms_));
  }
  config.bitrate_bps = bitrate_bps_;

  MaybeLogConfig(config);
  return config;
}

std::optional<int> AudioNetworkAdaptor::ChooseFrameLength() const {
  if (!target_audio_bitrate_bps_ || !overhead_bytes_per_packet_ ||
      !uplink_bandwidth_bps_) {
    return std::nullopt;
  }
  // The shortest frame length that leaves enough bitrate for the payload, or
  // else the longest one.
  for (int frame_length_ms : encoder_frame_lengths_ms_) {
    if (*uplink_bandwidth_bps_ -
            OverheadBps(*overhead_bytes_per_packet_, frame_length_ms) >
        kMinPayloadBitrateBps) {
      return frame_length_ms;
    }
  }
  return encoder_frame_lengths_ms_.back();
}

void AudioNetworkAdaptor::MaybeLogConfig(
    const AudioEncoderRuntimeConfig& config) {
  // `bitrate_bps` is set in every config.
  if (last_logged_config_.bitrate_bps &&
      last_logged_config_.frame_length_ms == config.frame_length_ms &&
      std::abs(*last_logged_config_.bitrate_bps - *config.bitrate_bps) <
          std::min(static_cast<int>(*last_logged_config_.bitrate_bps *
                                    kEventLogMinBitrateChangeFraction),
                   kEventLogMinBitrateChangeBps)) {
    return;
  }
  event_log_.Log(std::make_unique<RtcEventAudioNetworkAdaptation>(config));
  last_logged_config_ = config;
}

}  // namespace webrtc
