/*
 *  Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_AUDIO_CODING_AUDIO_NETWORK_ADAPTOR_AUDIO_NETWORK_ADAPTOR_H_
#define MODULES_AUDIO_CODING_AUDIO_NETWORK_ADAPTOR_AUDIO_NETWORK_ADAPTOR_H_

#include <cstddef>
#include <optional>
#include <vector>

#include "api/array_view.h"
#include "modules/audio_coding/audio_network_adaptor/include/audio_network_adaptor_config.h"

namespace webrtc {

class RtcEventLog;

// Chooses the frame length and bitrate of an audio encoder from network
// metrics, for encodings that set RTCRtpEncodingParameters.adaptivePtime.
class AudioNetworkAdaptor {
 public:
  // `event_log` must outlive this object.
  AudioNetworkAdaptor(RtcEventLog& event_log,
                      ArrayView<const int> encoder_frame_lengths_ms,
                      int initial_frame_length_ms,
                      int initial_bitrate_bps);
  ~AudioNetworkAdaptor();

  AudioNetworkAdaptor(const AudioNetworkAdaptor&) = delete;
  AudioNetworkAdaptor& operator=(const AudioNetworkAdaptor&) = delete;

  void SetUplinkBandwidth(int uplink_bandwidth_bps);
  void SetTargetAudioBitrate(int target_audio_bitrate_bps);
  void SetOverhead(size_t overhead_bytes_per_packet);

  // `frame_length_ms` is set once all three metrics are known. `bitrate_bps`
  // is always set.
  AudioEncoderRuntimeConfig GetEncoderRuntimeConfig();

 private:
  std::optional<int> ChooseFrameLength() const;
  void MaybeLogConfig(const AudioEncoderRuntimeConfig& config);

  RtcEventLog& event_log_;
  // Sorted, not empty.
  std::vector<int> encoder_frame_lengths_ms_;

  std::optional<int> uplink_bandwidth_bps_;
  std::optional<int> target_audio_bitrate_bps_;
  std::optional<int> overhead_bytes_per_packet_;

  int frame_length_ms_;
  int bitrate_bps_;
  AudioEncoderRuntimeConfig last_logged_config_;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_CODING_AUDIO_NETWORK_ADAPTOR_AUDIO_NETWORK_ADAPTOR_H_
