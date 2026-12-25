// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/device/wake_lock/wake_lock_provider.h"

#include <memory>
#include <utility>

#include "services/device/wake_lock/wake_lock.h"

namespace device {

WakeLockProvider::WakeLockProvider() = default;

WakeLockProvider::~WakeLockProvider() = default;

void WakeLockProvider::AddBinding(
    mojo::PendingReceiver<mojom::WakeLockProvider> receiver) {
  receivers_.Add(this, std::move(receiver));
}

void WakeLockProvider::GetWakeLock(
    mojom::WakeLockType type,
    mojom::WakeLockReason reason,
    const std::string& description,
    mojo::PendingReceiver<mojom::WakeLock> receiver) {
  wake_locks_.Add(std::make_unique<WakeLock>(type, reason, description),
                  std::move(receiver));
}

}  // namespace device
