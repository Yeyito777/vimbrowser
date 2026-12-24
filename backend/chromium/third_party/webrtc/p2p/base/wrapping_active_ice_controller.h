/*
 *  Copyright 2022 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef P2P_BASE_WRAPPING_ACTIVE_ICE_CONTROLLER_H_
#define P2P_BASE_WRAPPING_ACTIVE_ICE_CONTROLLER_H_

#include "api/task_queue/pending_task_safety_flag.h"
#include "api/task_queue/task_queue_base.h"
#include "p2p/base/basic_ice_controller.h"
#include "p2p/base/connection.h"
#include "p2p/base/ice_agent_interface.h"
#include "p2p/base/ice_switch_reason.h"
#include "p2p/base/transport_description.h"
#include "rtc_base/thread_annotations.h"

namespace webrtc {

// Decides which connection the ICE transport pings, uses and prunes. It asks a
// BasicIceController for each decision and applies it through the ICE agent.
//
// It is told by the ICE transport when
//   - the state of a connection changes
//   - a new connection should be selected as a result of an external event (eg.
//     a different connection nominated by the remote peer)
class WrappingActiveIceController {
 public:
  // Does not take ownership of the ICE agent, which must already exist and
  // outlive the ICE controller.
  WrappingActiveIceController(IceAgentInterface* ice_agent,
                              const BasicIceController::Args& args);
  ~WrappingActiveIceController();

  // Compute "STUN_ATTR_USE_CANDIDATE" for a STUN ping on the given connection.
  bool GetUseCandidateAttribute(const Connection* connection,
                                IceMode remote_ice_mode) const;

  void OnConnectionAdded(const Connection* connection);
  void OnConnectionPinged(const Connection* connection);
  void OnConnectionUpdated(const Connection* connection);
  void OnConnectionSwitched(const Connection* connection);
  void OnConnectionDestroyed(const Connection* connection);

  void OnSortAndSwitchRequest(IceSwitchReason reason);
  void OnImmediateSortAndSwitchRequest(IceSwitchReason reason);
  bool OnImmediateSwitchRequest(IceSwitchReason reason,
                                const Connection* selected);

 private:
  void MaybeStartPinging();
  void SelectAndPingConnection();
  void HandlePingResult(BasicIceController::PingResult result);

  void SortAndSwitchToBestConnection(IceSwitchReason reason);
  void HandleSwitchResult(IceSwitchReason reason_for_switch,
                          BasicIceController::SwitchResult result);
  void UpdateStateOnConnectionsResorted();

  void PruneConnections();

  TaskQueueBase* const network_thread_;
  ScopedTaskSafety task_safety_;

  bool started_pinging_ RTC_GUARDED_BY(network_thread_) = false;
  bool sort_pending_ RTC_GUARDED_BY(network_thread_) = false;
  const Connection* selected_connection_ RTC_GUARDED_BY(network_thread_) =
      nullptr;

  BasicIceController wrapped_ RTC_GUARDED_BY(network_thread_);
  IceAgentInterface& agent_ RTC_GUARDED_BY(network_thread_);
};

}  //  namespace webrtc


#endif  // P2P_BASE_WRAPPING_ACTIVE_ICE_CONTROLLER_H_
