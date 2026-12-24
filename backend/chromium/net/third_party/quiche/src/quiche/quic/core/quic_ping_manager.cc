// Copyright (c) 2022 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "quiche/quic/core/quic_ping_manager.h"

#include <algorithm>

#include "quiche/quic/core/quic_connection_alarms.h"
#include "quiche/quic/platform/api/quic_flags.h"

namespace quic {

QuicPingManager::QuicPingManager(Delegate* delegate, QuicAlarmProxy alarm)
    : delegate_(delegate), alarm_(alarm) {}

void QuicPingManager::SetAlarm(QuicTime now, bool should_keep_alive) {
  if (!should_keep_alive) {
    // Don't send a ping unless the application (ie: HTTP/3) says to, usually
    // because it is expecting a response from the peer.
    keep_alive_deadline_ = QuicTime::Zero();
    alarm_.Cancel();
    return;
  }
  // Clients send 15s PINGs to avoid NATs from timing out.
  keep_alive_deadline_ = now + keep_alive_timeout_;
  // Use 1s granularity for keep-alive time.
  alarm_.Update(keep_alive_deadline_, QuicTime::Delta::FromSeconds(1));
}

void QuicPingManager::OnAlarm() {
  if (!keep_alive_deadline_.IsInitialized()) {
    QUIC_BUG(quic_ping_manager_alarm_fires_unexpectedly)
        << "QuicPingManager alarm fires unexpectedly.";
    return;
  }
  // Please note, alarm does not get re-armed here, and we are relying on caller
  // to SetAlarm later.
  keep_alive_deadline_ = QuicTime::Zero();
  delegate_->OnKeepAliveTimeout();
}

void QuicPingManager::Stop() {
  alarm_.PermanentCancel();
  keep_alive_deadline_ = QuicTime::Zero();
}

}  // namespace quic
