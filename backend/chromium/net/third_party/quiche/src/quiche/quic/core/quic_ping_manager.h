// Copyright (c) 2022 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef QUICHE_QUIC_CORE_QUIC_PING_MANAGER_H_
#define QUICHE_QUIC_CORE_QUIC_PING_MANAGER_H_

#include <cstdint>

#include "quiche/quic/core/quic_alarm.h"
#include "quiche/quic/core/quic_alarm_factory.h"
#include "quiche/quic/core/quic_connection_alarms.h"
#include "quiche/quic/core/quic_constants.h"
#include "quiche/quic/core/quic_one_block_arena.h"
#include "quiche/quic/core/quic_time.h"
#include "quiche/quic/platform/api/quic_export.h"

namespace quic {

namespace test {
class QuicConnectionPeer;
class QuicPingManagerPeer;
}  // namespace test

// QuicPingManager manages the keep-alive alarm. When it fires, a packet is sent
// to extend the idle timeout and keep the connection alive.
class QUICHE_EXPORT QuicPingManager {
 public:
  // Interface that get notified when |alarm_| fires.
  class QUICHE_EXPORT Delegate {
   public:
    virtual ~Delegate() {}

    // Called when alarm fires.
    virtual void OnKeepAliveTimeout() = 0;
  };

  QuicPingManager(Delegate* delegate, QuicAlarmProxy alarm);

  // Called to set |alarm_|.
  void SetAlarm(QuicTime now, bool should_keep_alive);

  // Called when |alarm_| fires.
  void OnAlarm();

  // Called to stop |alarm_| permanently.
  void Stop();

  void set_keep_alive_timeout(QuicTime::Delta keep_alive_timeout) {
    QUICHE_DCHECK(!alarm_.IsSet());
    keep_alive_timeout_ = keep_alive_timeout;
  }

 private:
  friend class test::QuicConnectionPeer;
  friend class test::QuicPingManagerPeer;

  Delegate* delegate_;  // Not owned.

  QuicTime::Delta keep_alive_timeout_ =
      QuicTime::Delta::FromSeconds(kPingTimeoutSecs);

  QuicTime keep_alive_deadline_ = QuicTime::Zero();

  QuicAlarmProxy alarm_;

};

}  // namespace quic

#endif  // QUICHE_QUIC_CORE_QUIC_PING_MANAGER_H_
