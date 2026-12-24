// Copyright 2015 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef QUICHE_QUIC_CORE_CONGESTION_CONTROL_GENERAL_LOSS_ALGORITHM_H_
#define QUICHE_QUIC_CORE_CONGESTION_CONTROL_GENERAL_LOSS_ALGORITHM_H_

#include <algorithm>
#include <map>

#include "quiche/quic/core/quic_packets.h"
#include "quiche/quic/core/quic_time.h"
#include "quiche/quic/core/quic_types.h"
#include "quiche/quic/core/quic_unacked_packet_map.h"
#include "quiche/quic/platform/api/quic_export.h"

namespace quic {

class RttStats;

struct QUICHE_EXPORT LossDetectionStats {
  // Maximum sequence reordering observed in newly acked packets.
  QuicPacketCount sent_packets_max_sequence_reordering = 0;
  QuicPacketCount sent_packets_num_borderline_time_reorderings = 0;
  // Total detection response time for lost packets from this detection.
  // See QuicConnectionStats for the definition of detection response time.
  float total_loss_detection_response_time = 0.0;
};

// Class which can be configured to implement's TCP's approach of detecting loss
// when 3 nacks have been received for a packet or with a time threshold.
// Also implements TCP's early retransmit(RFC5827).
class QUICHE_EXPORT GeneralLossAlgorithm {
 public:
  GeneralLossAlgorithm() = default;
  GeneralLossAlgorithm(const GeneralLossAlgorithm&) = delete;
  GeneralLossAlgorithm& operator=(const GeneralLossAlgorithm&) = delete;
  ~GeneralLossAlgorithm() = default;

  // Uses |largest_acked| and time to decide when packets are lost.
  LossDetectionStats DetectLosses(const QuicUnackedPacketMap& unacked_packets,
                                  QuicTime time,
                                  const RttStats& rtt_stats,
                                  QuicPacketNumber largest_newly_acked,
                                  const AckedPacketVector& packets_acked,
                                  LostPacketVector* packets_lost);

  // Returns a non-zero value when the early retransmit timer is active.
  QuicTime GetLossTimeout() const;

  // Called to increases time and/or packet threshold.
  void SpuriousLossDetected(const QuicUnackedPacketMap& unacked_packets,
                            const RttStats& rtt_stats,
                            QuicTime ack_receive_time,
                            QuicPacketNumber packet_number,
                            QuicPacketNumber previous_largest_acked);

  void Initialize(PacketNumberSpace packet_number_space);

  void Reset();

 private:
  QuicTime loss_detection_timeout_ = QuicTime::Zero();
  // Reordering threshold for loss detection.
  QuicPacketCount reordering_threshold_ = kDefaultPacketReorderingThreshold;
  // The least in flight packet. Loss detection should start from this. Please
  // note, least_in_flight_ could be largest packet ever sent + 1.
  QuicPacketNumber least_in_flight_{1};
  PacketNumberSpace packet_number_space_ = NUM_PACKET_NUMBER_SPACES;
};

}  // namespace quic

#endif  // QUICHE_QUIC_CORE_CONGESTION_CONTROL_GENERAL_LOSS_ALGORITHM_H_
