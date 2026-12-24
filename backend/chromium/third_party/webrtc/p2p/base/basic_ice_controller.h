/*
 *  Copyright 2019 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef P2P_BASE_BASIC_ICE_CONTROLLER_H_
#define P2P_BASE_BASIC_ICE_CONTROLLER_H_

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "api/environment/environment.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "p2p/base/connection.h"
#include "p2p/base/ice_switch_reason.h"
#include "p2p/base/ice_transport_internal.h"
#include "p2p/base/p2p_constants.h"
#include "p2p/base/transport_description.h"
#include "rtc_base/network.h"

namespace webrtc {

struct IceRecheckEvent {
  IceRecheckEvent(IceSwitchReason _reason, int _recheck_delay_ms)
      : reason(_reason), recheck_delay_ms(_recheck_delay_ms) {}

  IceSwitchReason reason;
  int recheck_delay_ms;
};

// Decides
// - which connection to ping
// - which connection to use
// - which connection to prune
//
// The P2PTransportChannel owns (creates and destroys) Connections and gives
// const pointers to them to this class using `AddConnection`. Anything that
// changes a Connection is returned to the caller, who carries it out.
//
// When a Connection gets destroyed, `OnConnectionDestroyed` is called.
class BasicIceController {
 public:
  struct Args {
    Environment env;
    std::function<IceTransportStateInternal()> ice_transport_state_func;
    std::function<IceRole()> ice_role_func;
    std::function<bool(const Connection*)> is_connection_pruned_func;
  };

  // This represents the result of a switch call.
  struct SwitchResult {
    // Connection that we should (optionally) switch to.
    std::optional<const Connection*> connection;

    // An optional recheck event for when a Switch() should be attempted again.
    std::optional<IceRecheckEvent> recheck_event;
  };

  // This represents the result of a call to GetConnectionToPing.
  struct PingResult {
    PingResult(const Connection* conn, TimeDelta recheck_delay)
        : connection(conn ? std::optional(conn) : std::nullopt),
          recheck_delay_ms(recheck_delay.ms()) {}

    // Connection that we should (optionally) ping.
    const std::optional<const Connection*> connection;

    // The delay before GetConnectionToPing() shall be called again.
    //
    // Since this class determines which connection to ping and only returns one
    // connection at a time, the recheck_delay_ms does not have any obvious
    // implication on bitrate for pings. E.g the recheck_delay will be shorter
    // if there are more connections available.
    const int recheck_delay_ms = 0;
  };

  explicit BasicIceController(const Args& args);
  ~BasicIceController();

  void SetSelectedConnection(const Connection* selected_connection);
  void AddConnection(const Connection* connection);
  void OnConnectionDestroyed(const Connection* connection);
  // Is there a pingable connection ?
  // This function is used to boot-strap pinging, after this returns true
  // GetConnectionToPing() will be called periodically.
  bool HasPingableConnection() const;

  // Selects a connection to Ping, or nullptr if none.
  PingResult GetConnectionToPing(Timestamp last_ping_sent);

  // Compute the "STUN_ATTR_USE_CANDIDATE" for `conn`.
  bool GetUseCandidateAttr(const Connection* conn,
                           IceMode remote_ice_mode) const;

  // Check if we should switch to `connection`.
  // This method is called for IceSwitchReasons that can switch directly
  // i.e without resorting.
  SwitchResult ShouldSwitchConnection(IceSwitchReason reason,
                                      const Connection* connection);
  // Sort connections and check if we should switch.
  SwitchResult SortAndSwitchConnection(IceSwitchReason reason);

  std::vector<const Connection*> PruneConnections();

  void MarkConnectionPinged(const Connection* conn);

 private:
  const Connection* FindNextPingableConnection();

  // A transport channel is weak if the current best connection is either
  // not receiving or not writable, or if there is no best connection at all.
  bool weak() const {
    return !selected_connection_ || selected_connection_->weak();
  }

  const Connection* FindOldestConnectionNeedingTriggeredCheck(Timestamp now);
  // Between `conn1` and `conn2`, this function returns the one which should
  // be pinged first.
  const Connection* MorePingable(const Connection* conn1,
                                 const Connection* conn2);
  // Compare the last_ping_sent time and return the one least recently pinged.
  const Connection* LeastRecentlyPinged(const Connection* conn1,
                                        const Connection* conn2);

  bool IsPingable(const Connection* conn, Timestamp now) const;
  bool IsBackupConnection(const Connection* conn) const;
  // Whether a writable connection is past its ping interval and needs to be
  // pinged again.
  bool WritableConnectionPastPingInterval(const Connection* conn,
                                          Timestamp now) const;
  TimeDelta CalculateActiveWritablePingInterval(const Connection* conn,
                                                Timestamp now) const;

  std::map<const Network*, const Connection*> GetBestConnectionByNetwork()
      const;
  std::vector<const Connection*> GetBestWritableConnectionPerNetwork() const;

  bool ReadyToSend(const Connection* connection) const;

  int CompareCandidatePairNetworks(const Connection* a,
                                   const Connection* b) const;

  // The methods below return a positive value if `a` is preferable to `b`,
  // a negative value if `b` is preferable, and 0 if they're equally preferable.
  // If `receiving_unchanged_threshold` is set, then when `b` is receiving and
  // `a` is not, returns a negative value only if `b` has been in receiving
  // state and `a` has been in not receiving state since
  // `receiving_unchanged_threshold` and sets
  // `missed_receiving_unchanged_threshold` to true otherwise.
  int CompareConnectionStates(
      const Connection* a,
      const Connection* b,
      std::optional<int64_t> receiving_unchanged_threshold,
      bool* missed_receiving_unchanged_threshold) const;
  int CompareConnectionCandidates(const Connection* a,
                                  const Connection* b) const;
  // Compares two connections based on the connection states
  // (writable/receiving/connected), nomination states, last data received time,
  // and static preferences. Does not include latency. Used by both sorting
  // and ShouldSwitchSelectedConnection().
  // Returns a positive value if `a` is better than `b`.
  int CompareConnections(const Connection* a,
                         const Connection* b,
                         std::optional<int64_t> receiving_unchanged_threshold,
                         bool* missed_receiving_unchanged_threshold) const;

  const Environment env_;
  std::function<IceTransportStateInternal()> ice_transport_state_func_;
  std::function<IceRole()> ice_role_func_;
  std::function<bool(const Connection*)> is_connection_pruned_func_;

  // `connections_` is a sorted list with the first one always be the
  // `selected_connection_` when it's not nullptr. The combination of
  // `pinged_connections_` and `unpinged_connections_` has the same
  // connections as `connections_`. These 2 sets maintain whether a
  // connection should be pinged next or not.
  const Connection* selected_connection_ = nullptr;
  std::vector<const Connection*> connections_;
  std::set<const Connection*> pinged_connections_;
  std::set<const Connection*> unpinged_connections_;
};

}  //  namespace webrtc


#endif  // P2P_BASE_BASIC_ICE_CONTROLLER_H_
