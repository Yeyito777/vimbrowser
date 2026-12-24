// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef NET_NQE_NETWORK_QUALITY_ESTIMATOR_PARAMS_H_
#define NET_NQE_NETWORK_QUALITY_ESTIMATOR_PARAMS_H_

#include <stddef.h>
#include <stdint.h>

#include <array>

#include "base/time/time.h"
#include "net/base/net_export.h"
#include "net/base/network_change_notifier.h"
#include "net/nqe/effective_connection_type.h"
#include "net/nqe/network_quality.h"

namespace net {

// HTTP RTT thresholds for different effective connection types.
inline constexpr std::array<base::TimeDelta, EFFECTIVE_CONNECTION_TYPE_LAST>
    kHttpRttEffectiveConnectionTypeThresholds = {
        base::Milliseconds(0),    base::Milliseconds(0),
        base::Milliseconds(2010), base::Milliseconds(1420),
        base::Milliseconds(272),  base::Milliseconds(0)};

// The configuration of the network quality estimator.
struct NET_EXPORT NetworkQualityEstimatorParams {
  // A throughput observation is taken only when the network is considered as
  // fully utilized, which takes this many requests in flight.
  static constexpr size_t kThroughputMinRequestsInFlight = 5;

  // Tiny transfer sizes may give inaccurate throughput results.
  // Minimum size of the transfer over which the throughput is computed.
  static constexpr int64_t kThroughputMinTransferSizeBits = 32 * 8 * 1000;

  // Time after which the weight of an observation has halved.
  static constexpr base::TimeDelta kObservationHalfLife = base::Minutes(1);

  // Number of observations an ObservationBuffer keeps.
  static constexpr size_t kObservationBufferSize = 300;

  // The minimum interval between consecutive notifications to a single socket
  // watcher.
  static constexpr base::TimeDelta kMinSocketWatcherNotificationInterval =
      base::Milliseconds(1000);

  // Socket watchers on the estimator's own sequence may notify more often than
  // that, as long as all of them together are quiet for this long.
  static constexpr base::TimeDelta kSocketWatchersMinNotificationInterval =
      base::Milliseconds(200);

  // An HTTP RTT estimate is capped at this multiple of the end to end RTT.
  static constexpr double kUpperBoundHttpRttEndToEndRttMultiplier = 3.0;

  // A request is hanging if its HTTP RTT is at least this multiple of the
  // transport (or end to end) RTT, and that multiple of the HTTP RTT estimate,
  // and above the minimum.
  static constexpr int kHangingRequestTransportRttMultiplier = 8;
  static constexpr int kHangingRequestHttpRttMultiplier = 6;
  static constexpr base::TimeDelta kHangingRequestMinHttpRtt =
      base::Milliseconds(500);

  // Number of transport RTT samples needed before the transport RTT is used to
  // bound or judge an HTTP RTT.
  static constexpr size_t kHttpRttTransportRttMinCount = 5;

  // A request in flight is hanging if no data arrived for this multiple of the
  // HTTP RTT, and for at least the minimum duration.
  static constexpr int kHangingRequestDurationHttpRttMultiplier = 5;
  static constexpr base::TimeDelta kHangingRequestMinDuration =
      base::Milliseconds(3000);

  // Number of new observations after which the effective connection type is
  // computed again.
  static constexpr size_t kCountNewObservationsReceivedComputeEct = 50;

  // The throughput estimate is capped at this multiple of the typical
  // throughput of the effective connection type.
  static constexpr double kUpperBoundTypicalKbpsMultiplier = 3.5;

  // Returns the default observation for connection `type`, used to determine
  // the network quality in absence of any other information.
  static nqe::internal::NetworkQuality DefaultObservation(
      NetworkChangeNotifier::ConnectionType type);

  // Returns the typical network quality for connection `type`.
  static nqe::internal::NetworkQuality TypicalNetworkQuality(
      EffectiveConnectionType type);

  // Returns the typical HTTP RTT that maps to `effective_connection_type`.
  static base::TimeDelta GetDefaultTypicalHttpRtt(
      EffectiveConnectionType effective_connection_type);

  // Returns the typical downlink throughput that maps to
  // `effective_connection_type`.
  static int32_t GetDefaultTypicalDownlinkKbps(
      EffectiveConnectionType effective_connection_type);
};

}  // namespace net

#endif  // NET_NQE_NETWORK_QUALITY_ESTIMATOR_PARAMS_H_
