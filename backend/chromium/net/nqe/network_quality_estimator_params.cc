// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/nqe/network_quality_estimator_params.h"

#include "base/notreached.h"

namespace net {

namespace {

// Typical HTTP RTT value corresponding to a given WebEffectiveConnectionType
// value. Taken from
// https://cs.chromium.org/chromium/src/net/nqe/network_quality_estimator_params.cc.
constexpr std::array<base::TimeDelta, EFFECTIVE_CONNECTION_TYPE_LAST>
    kTypicalHttpRttEffectiveConnectionType = {
        base::Milliseconds(0),    base::Milliseconds(0),
        base::Milliseconds(3600), base::Milliseconds(1800),
        base::Milliseconds(450),  base::Milliseconds(175),
};

// Typical downlink throughput (in Mbps) value corresponding to a given
// WebEffectiveConnectionType value. Taken from
// https://cs.chromium.org/chromium/src/net/nqe/network_quality_estimator_params.cc.
constexpr std::array<int32_t, EFFECTIVE_CONNECTION_TYPE_LAST>
    kTypicalDownlinkKbpsEffectiveConnectionType = {0, 0, 40, 75, 400, 1600};

}  // namespace

// static
nqe::internal::NetworkQuality NetworkQualityEstimatorParams::DefaultObservation(
    NetworkChangeNotifier::ConnectionType type) {
  switch (type) {
    case NetworkChangeNotifier::CONNECTION_UNKNOWN:
      return {base::Milliseconds(115), base::Milliseconds(55), 1961};
    case NetworkChangeNotifier::CONNECTION_ETHERNET:
      return {base::Milliseconds(90), base::Milliseconds(33), 1456};
    case NetworkChangeNotifier::CONNECTION_WIFI:
      return {base::Milliseconds(116), base::Milliseconds(66), 2658};
    case NetworkChangeNotifier::CONNECTION_2G:
      return {base::Milliseconds(1726), base::Milliseconds(1531), 74};
    case NetworkChangeNotifier::CONNECTION_3G:
      return {base::Milliseconds(273), base::Milliseconds(209), 749};
    case NetworkChangeNotifier::CONNECTION_4G:
      return {base::Milliseconds(137), base::Milliseconds(80), 1708};
    case NetworkChangeNotifier::CONNECTION_5G:
      return nqe::internal::NetworkQuality();
    case NetworkChangeNotifier::CONNECTION_NONE:
      return {base::Milliseconds(163), base::Milliseconds(83), 575};
    case NetworkChangeNotifier::CONNECTION_BLUETOOTH:
      return {base::Milliseconds(385), base::Milliseconds(318), 476};
  }
  NOTREACHED();
}

// static
nqe::internal::NetworkQuality
NetworkQualityEstimatorParams::TypicalNetworkQuality(
    EffectiveConnectionType type) {
  base::TimeDelta transport_rtt;
  switch (type) {
    case EFFECTIVE_CONNECTION_TYPE_UNKNOWN:
    case EFFECTIVE_CONNECTION_TYPE_OFFLINE:
      return nqe::internal::NetworkQuality();
    case EFFECTIVE_CONNECTION_TYPE_SLOW_2G:
      transport_rtt = base::Milliseconds(3000);
      break;
    case EFFECTIVE_CONNECTION_TYPE_2G:
      transport_rtt = base::Milliseconds(1500);
      break;
    case EFFECTIVE_CONNECTION_TYPE_3G:
      transport_rtt = base::Milliseconds(400);
      break;
    case EFFECTIVE_CONNECTION_TYPE_4G:
      transport_rtt = base::Milliseconds(125);
      break;
    case EFFECTIVE_CONNECTION_TYPE_LAST:
      NOTREACHED();
  }
  return {kTypicalHttpRttEffectiveConnectionType[type], transport_rtt,
          kTypicalDownlinkKbpsEffectiveConnectionType[type]};
}

// static
base::TimeDelta NetworkQualityEstimatorParams::GetDefaultTypicalHttpRtt(
    EffectiveConnectionType effective_connection_type) {
  return kTypicalHttpRttEffectiveConnectionType[effective_connection_type];
}

// static
int32_t NetworkQualityEstimatorParams::GetDefaultTypicalDownlinkKbps(
    EffectiveConnectionType effective_connection_type) {
  return kTypicalDownlinkKbpsEffectiveConnectionType[effective_connection_type];
}

}  // namespace net
