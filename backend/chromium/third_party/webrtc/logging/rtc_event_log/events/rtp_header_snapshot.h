/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef LOGGING_RTC_EVENT_LOG_EVENTS_RTP_HEADER_SNAPSHOT_H_
#define LOGGING_RTC_EVENT_LOG_EVENTS_RTP_HEADER_SNAPSHOT_H_

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "absl/container/inlined_vector.h"
#include "modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "modules/rtp_rtcp/source/rtp_packet.h"

namespace webrtc {

// What an event log records about an RTP packet: its header and its sizes.
// The log keeps thousands of packet events for when a recording starts.
// An RtpPacket copy shares the packet's buffer, so each of those would keep
// a whole media payload alive. This copies just the header, normally without
// any allocation of its own.
class RtpHeaderSnapshot {
 public:
  explicit RtpHeaderSnapshot(const RtpPacket& packet);
  RtpHeaderSnapshot(const RtpHeaderSnapshot&);
  ~RtpHeaderSnapshot();

  bool Marker() const { return marker_; }
  uint8_t PayloadType() const { return payload_type_; }
  uint16_t SequenceNumber() const { return sequence_number_; }
  uint32_t Timestamp() const { return timestamp_; }
  uint32_t Ssrc() const { return ssrc_; }

  std::span<const uint8_t> header() const { return header_; }
  size_t payload_size() const { return payload_size_; }
  size_t padding_size() const { return padding_size_; }
  size_t size() const { return header_.size() + payload_size_ + padding_size_; }

  template <typename Extension>
  bool HasExtension() const {
    return Find(Extension::kId) != nullptr;
  }

  template <typename Extension>
  std::span<const uint8_t> GetRawExtension() const {
    const ExtensionEntry* entry = Find(Extension::kId);
    if (entry == nullptr) {
      return {};
    }
    return header().subspan(entry->offset, entry->length);
  }

  template <typename Extension, typename... Values>
  bool GetExtension(Values&&... values) const {
    std::span<const uint8_t> raw = GetRawExtension<Extension>();
    return !raw.empty() &&
           Extension::Parse(raw, std::forward<Values>(values)...);
  }

 private:
  struct ExtensionEntry {
    uint8_t type;
    uint8_t length;
    uint16_t offset;
  };

  const ExtensionEntry* Find(RTPExtensionType type) const;

  const uint32_t timestamp_;
  const uint32_t ssrc_;
  const uint32_t payload_size_;
  const uint16_t sequence_number_;
  const uint8_t padding_size_;
  const uint8_t payload_type_;
  const bool marker_;
  absl::InlinedVector<ExtensionEntry, 6> extensions_;
  const absl::InlinedVector<uint8_t, 48> header_;
};

}  // namespace webrtc

#endif  // LOGGING_RTC_EVENT_LOG_EVENTS_RTP_HEADER_SNAPSHOT_H_
