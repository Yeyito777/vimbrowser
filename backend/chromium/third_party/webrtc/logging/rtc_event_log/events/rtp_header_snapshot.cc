/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "logging/rtc_event_log/events/rtp_header_snapshot.h"

#include <cstdint>
#include <span>

#include "modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "modules/rtp_rtcp/source/rtp_packet.h"
#include "rtc_base/checks.h"
#include "rtc_base/numerics/safe_conversions.h"

namespace webrtc {

RtpHeaderSnapshot::RtpHeaderSnapshot(const RtpPacket& packet)
    : timestamp_(packet.Timestamp()),
      ssrc_(packet.Ssrc()),
      payload_size_(dchecked_cast<uint32_t>(packet.payload_size())),
      sequence_number_(packet.SequenceNumber()),
      padding_size_(dchecked_cast<uint8_t>(packet.padding_size())),
      payload_type_(packet.PayloadType()),
      marker_(packet.Marker()),
      header_(packet.data(), packet.data() + packet.headers_size()) {
  for (int i = kRtpExtensionNone + 1; i < kRtpExtensionNumberOfExtensions;
       ++i) {
    const RTPExtensionType type = static_cast<RTPExtensionType>(i);
    if (!packet.HasExtension(type)) {
      continue;
    }
    // The ID, and so the packet's extension map, isn't needed after this.
    std::span<const uint8_t> value = packet.FindExtension(type);
    extensions_.push_back(
        {.type = dchecked_cast<uint8_t>(i),
         .length = dchecked_cast<uint8_t>(value.size()),
         .offset = dchecked_cast<uint16_t>(value.data() - packet.data())});
    RTC_DCHECK_LE(extensions_.back().offset + value.size(), header_.size());
  }
}

RtpHeaderSnapshot::RtpHeaderSnapshot(const RtpHeaderSnapshot&) = default;

RtpHeaderSnapshot::~RtpHeaderSnapshot() = default;

const RtpHeaderSnapshot::ExtensionEntry* RtpHeaderSnapshot::Find(
    RTPExtensionType type) const {
  for (const ExtensionEntry& extension : extensions_) {
    if (extension.type == type) {
      return &extension;
    }
  }
  return nullptr;
}

}  // namespace webrtc
