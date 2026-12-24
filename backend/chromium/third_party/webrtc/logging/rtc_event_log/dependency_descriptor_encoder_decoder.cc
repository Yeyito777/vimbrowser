/*
 *  Copyright (c) 2023 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "logging/rtc_event_log/dependency_descriptor_encoder_decoder.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "logging/rtc_event_log/encoder/delta_encoding.h"
#include "logging/rtc_event_log/encoder/optional_blob_encoding.h"
#include "logging/rtc_event_log/rtc_event_log2_proto_include.h"  // IWYU pragma: keep
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"

namespace webrtc {

// static
std::optional<rtclog2::DependencyDescriptorsWireInfo>
RtcEventLogDependencyDescriptorEncoderDecoder::Encode(
    const std::vector<ArrayView<const uint8_t>>& raw_dd_data) {
  if (raw_dd_data.empty()) {
    return {};
  }

  for (const auto& dd : raw_dd_data) {
    if (!dd.empty() && dd.size() < 3) {
      RTC_LOG(LS_WARNING) << "DependencyDescriptor size not valid.";
      return {};
    }
  }

  rtclog2::DependencyDescriptorsWireInfo res;
  const ArrayView<const uint8_t>& base_dd = raw_dd_data[0];
  auto delta_dds =
      MakeArrayView(raw_dd_data.data(), raw_dd_data.size()).subspan(1);

  // Start and end bit.
  {
    std::optional<uint32_t> start_end_bit;
    if (!base_dd.empty()) {
      start_end_bit = (base_dd[0] >> 6);
      res.set_start_end_bit(*start_end_bit);
    }
    if (!delta_dds.empty()) {
      std::vector<std::optional<uint64_t>> values(delta_dds.size());
      for (size_t i = 0; i < delta_dds.size(); ++i) {
        if (!delta_dds[i].empty()) {
          values[i] = delta_dds[i][0] >> 6;
        }
      }
      std::string encoded_deltas = EncodeDeltas(start_end_bit, values);
      if (!encoded_deltas.empty()) {
        res.set_start_end_bit_deltas(encoded_deltas);
      }
    }
  }

  // Template IDs.
  {
    std::optional<uint32_t> template_id;
    if (!base_dd.empty()) {
      template_id = (base_dd[0] & 0b0011'1111);
      res.set_template_id(*template_id);
    }

    if (!delta_dds.empty()) {
      std::vector<std::optional<uint64_t>> values(delta_dds.size());
      for (size_t i = 0; i < delta_dds.size(); ++i) {
        if (!delta_dds[i].empty()) {
          values[i] = delta_dds[i][0] & 0b0011'1111;
        }
      }
      std::string encoded_deltas = EncodeDeltas(template_id, values);
      if (!encoded_deltas.empty()) {
        res.set_template_id_deltas(encoded_deltas);
      }
    }
  }

  // Frame IDs.
  {
    std::optional<uint32_t> frame_id;
    if (!base_dd.empty()) {
      frame_id = (uint16_t{base_dd[1]} << 8) + base_dd[2];
      res.set_frame_id(*frame_id);
    }

    if (!delta_dds.empty()) {
      std::vector<std::optional<uint64_t>> values(delta_dds.size());
      for (size_t i = 0; i < delta_dds.size(); ++i) {
        if (!delta_dds[i].empty()) {
          values[i] = (uint16_t{delta_dds[i][1]} << 8) + delta_dds[i][2];
        }
      }
      std::string encoded_deltas = EncodeDeltas(frame_id, values);
      if (!encoded_deltas.empty()) {
        res.set_frame_id_deltas(encoded_deltas);
      }
    }
  }

  // Extended info
  {
    std::vector<std::optional<std::string>> values(raw_dd_data.size());
    for (size_t i = 0; i < raw_dd_data.size(); ++i) {
      if (raw_dd_data[i].size() > 3) {
        auto extended_info = raw_dd_data[i].subspan(3);
        values[i] = {reinterpret_cast<const char*>(extended_info.data()),
                     extended_info.size()};
      }
    }

    std::string encoded_blobs = EncodeOptionalBlobs(values);
    if (!encoded_blobs.empty()) {
      res.set_extended_infos(encoded_blobs);
    }
  }

  return res;
}

}  // namespace webrtc
