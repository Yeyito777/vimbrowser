// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_DEVICE_WAKE_LOCK_WAKE_LOCK_PROVIDER_H_
#define SERVICES_DEVICE_WAKE_LOCK_WAKE_LOCK_PROVIDER_H_

#include <string>

#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "mojo/public/cpp/bindings/unique_receiver_set.h"
#include "services/device/public/mojom/wake_lock_provider.mojom.h"

namespace device {

// Serves requests for WakeLock connections and owns the wake locks.
class WakeLockProvider : public mojom::WakeLockProvider {
 public:
  WakeLockProvider();

  WakeLockProvider(const WakeLockProvider&) = delete;
  WakeLockProvider& operator=(const WakeLockProvider&) = delete;

  ~WakeLockProvider() override;

  // Adds this receiver to |receivers_|.
  void AddBinding(mojo::PendingReceiver<mojom::WakeLockProvider> receiver);

  // mojom::WakeLockProvider:
  void GetWakeLock(mojom::WakeLockType type,
                   mojom::WakeLockReason reason,
                   const std::string& description,
                   mojo::PendingReceiver<mojom::WakeLock> receiver) override;

 private:
  mojo::ReceiverSet<mojom::WakeLockProvider> receivers_;
  mojo::UniqueReceiverSet<mojom::WakeLock> wake_locks_;
};

}  // namespace device

#endif  // SERVICES_DEVICE_WAKE_LOCK_WAKE_LOCK_PROVIDER_H_
