// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/device/wake_lock/wake_lock.h"

#include "base/task/single_thread_task_runner.h"

namespace device {

WakeLock::WakeLock(mojom::WakeLockType type,
                   mojom::WakeLockReason reason,
                   const std::string& description)
    : type_(type), reason_(reason), description_(description) {}

WakeLock::~WakeLock() = default;

void WakeLock::RequestWakeLock() {
  if (!wake_lock_) {
    wake_lock_ = std::make_unique<PowerSaveBlocker>(
        type_, reason_, description_,
        base::SingleThreadTaskRunner::GetCurrentDefault());
  }
}

void WakeLock::CancelWakeLock() {
  wake_lock_.reset();
}

}  // namespace device
