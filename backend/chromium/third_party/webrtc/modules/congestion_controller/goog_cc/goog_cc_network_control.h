/*
 *  Copyright (c) 2018 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_CONGESTION_CONTROLLER_GOOG_CC_GOOG_CC_NETWORK_CONTROL_H_
#define MODULES_CONGESTION_CONTROLLER_GOOG_CC_GOOG_CC_NETWORK_CONTROL_H_

#include <stdint.h>

#include <deque>
#include <memory>
#include <optional>
#include <vector>

#include "api/environment/environment.h"
#include "api/transport/network_control.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "modules/congestion_controller/goog_cc/alr_detector.h"
#include "modules/congestion_controller/goog_cc/congestion_window_pushback_controller.h"
#include "modules/congestion_controller/goog_cc/delay_based_bwe.h"
#include "modules/congestion_controller/goog_cc/loss_based_bwe_v2.h"
#include "modules/congestion_controller/goog_cc/probe_bitrate_estimator.h"
#include "modules/congestion_controller/goog_cc/probe_controller.h"
#include "modules/congestion_controller/goog_cc/robust_throughput_estimator.h"
#include "modules/congestion_controller/goog_cc/send_side_bandwidth_estimation.h"

namespace webrtc {

// Uses information about network state and traffic to estimate network parameters
// such as round trip time and bandwidth. Must be used in a non-concurrent
// fashion.
class GoogCcNetworkController {
 public:
  explicit GoogCcNetworkController(NetworkControllerConfig config);

  GoogCcNetworkController(const GoogCcNetworkController&) = delete;
  GoogCcNetworkController& operator=(const GoogCcNetworkController&) = delete;

  ~GoogCcNetworkController();

  // How often OnProcessInterval() should be called.
  static constexpr TimeDelta kProcessInterval = TimeDelta::Millis(25);

  NetworkControlUpdate OnNetworkAvailability(NetworkAvailability msg);
  NetworkControlUpdate OnNetworkRouteChange(NetworkRouteChange msg);
  NetworkControlUpdate OnProcessInterval(ProcessInterval msg);
  NetworkControlUpdate OnRemoteBitrateReport(RemoteBitrateReport msg);
  NetworkControlUpdate OnRoundTripTimeUpdate(RoundTripTimeUpdate msg);
  NetworkControlUpdate OnSentPacket(SentPacket msg);
  NetworkControlUpdate OnStreamsConfig(StreamsConfig msg);
  NetworkControlUpdate OnTargetRateConstraints(
      TargetRateConstraints msg);
  NetworkControlUpdate OnTransportLossReport(TransportLossReport msg);
  NetworkControlUpdate OnTransportPacketsFeedback(
      TransportPacketsFeedback msg);
  NetworkControlUpdate OnNetworkStateEstimate(
      NetworkStateEstimate msg);

 private:
  std::vector<ProbeClusterConfig> ResetConstraints(
      TargetRateConstraints new_constraints);
  void ClampConstraints();
  void MaybeTriggerOnNetworkChanged(NetworkControlUpdate* update,
                                    Timestamp at_time);
  void UpdateCongestionWindowSize();
  PacerConfig GetPacingRates(Timestamp at_time) const;

  const Environment env_;
  const std::unique_ptr<ProbeController> probe_controller_;
  CongestionWindowPushbackController congestion_window_pushback_controller_;

  SendSideBandwidthEstimation bandwidth_estimation_;
  AlrDetector alr_detector_;
  std::unique_ptr<ProbeBitrateEstimator> probe_bitrate_estimator_;
  std::unique_ptr<DelayBasedBwe> delay_based_bwe_;
  std::unique_ptr<RobustThroughputEstimator> throughput_estimator_;

  std::optional<NetworkControllerConfig> initial_config_;

  DataRate min_target_rate_ = DataRate::Zero();
  DataRate min_data_rate_ = DataRate::Zero();
  DataRate max_data_rate_ = DataRate::PlusInfinity();
  std::optional<DataRate> starting_rate_;

  bool first_packet_sent_ = false;
  bool first_transport_feedback_received_ = false;

  std::optional<NetworkStateEstimate> estimate_;

  std::deque<int64_t> feedback_max_rtts_;

  DataRate last_loss_based_target_rate_;
  DataRate last_pushback_target_rate_;
  LossBasedState last_loss_base_state_;

  std::optional<uint8_t> last_estimated_fraction_loss_ = 0;
  TimeDelta last_estimated_round_trip_time_ = TimeDelta::PlusInfinity();

  std::optional<double> pacing_factor_;
  TimeDelta pacing_time_window_;
  DataRate min_total_allocated_bitrate_;
  DataRate max_padding_rate_;

  bool previously_in_alr_ = false;

  std::optional<DataSize> current_data_window_;
};

}  // namespace webrtc

#endif  // MODULES_CONGESTION_CONTROLLER_GOOG_CC_GOOG_CC_NETWORK_CONTROL_H_
