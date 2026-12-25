// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_DEVICE_WAKE_LOCK_WAKE_LOCK_H_
#define SERVICES_DEVICE_WAKE_LOCK_WAKE_LOCK_H_

#include <memory>
#include <string>

#include "services/device/public/mojom/wake_lock.mojom.h"
#include "services/device/wake_lock/power_save_blocker/power_save_blocker.h"

namespace device {

// Holds a PowerSaveBlocker while its client asks for one. Destroyed, which
// also releases the blocker, when the client disconnects.
class WakeLock : public mojom::WakeLock {
 public:
  WakeLock(mojom::WakeLockType type,
           mojom::WakeLockReason reason,
           const std::string& description);

  WakeLock(const WakeLock&) = delete;
  WakeLock& operator=(const WakeLock&) = delete;

  ~WakeLock() override;

  // mojom::WakeLock:
  void RequestWakeLock() override;
  void CancelWakeLock() override;

 private:
  const mojom::WakeLockType type_;
  const mojom::WakeLockReason reason_;
  const std::string description_;

  // The actual power save blocker for screen.
  std::unique_ptr<PowerSaveBlocker> wake_lock_;
};

}  // namespace device

#endif  // SERVICES_DEVICE_WAKE_LOCK_WAKE_LOCK_H_
