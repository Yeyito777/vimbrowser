// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/base/accelerators/global_accelerator_listener/global_accelerator_listener.h"

#include <vector>

#include "base/check.h"
#include "ui/base/accelerators/accelerator.h"

namespace ui {

GlobalAcceleratorListener::GlobalAcceleratorListener() = default;

GlobalAcceleratorListener::~GlobalAcceleratorListener() {
  DCHECK(accelerator_map_.empty());  // Make sure we've cleaned up.
}

bool GlobalAcceleratorListener::RegisterAccelerator(
    const ui::Accelerator& accelerator,
    Observer* observer) {
  if (IsShortcutHandlingSuspended()) {
    return false;
  }

  AcceleratorMap::const_iterator it = accelerator_map_.find(accelerator);
  if (it != accelerator_map_.end()) {
    // The accelerator has been registered.
    return false;
  }

  if (!StartListeningForAccelerator(accelerator)) {
    // If the platform-specific registration fails, mostly likely the
    // accelerator has been registered by other native applications.
    return false;
  }

  if (accelerator_map_.empty()) {
    StartListening();
  }

  accelerator_map_[accelerator] = observer;
  return true;
}

void GlobalAcceleratorListener::UnregisterAccelerator(
    const ui::Accelerator& accelerator,
    Observer* observer) {
  auto it = accelerator_map_.find(accelerator);
  // We should never get asked to unregister something that we didn't register.
  CHECK(it != accelerator_map_.end());
  // The caller should call this function with the right observer.
  DCHECK(it->second == observer);

  if (!shortcut_handling_suspended_) {
    StopListeningForAccelerator(accelerator);
  }
  accelerator_map_.erase(it);
  if (accelerator_map_.empty()) {
    StopListening();
  }
}

void GlobalAcceleratorListener::UnregisterAccelerators(Observer* observer) {
  auto it = accelerator_map_.begin();
  while (it != accelerator_map_.end()) {
    if (it->second == observer) {
      auto to_remove = it++;
      UnregisterAccelerator(to_remove->first, observer);
    } else {
      ++it;
    }
  }
}

bool GlobalAcceleratorListener::IsShortcutHandlingSuspended() const {
  return shortcut_handling_suspended_;
}

void GlobalAcceleratorListener::NotifyKeyPressed(
    const ui::Accelerator& accelerator) {
  auto iter = accelerator_map_.find(accelerator);

  // This should never occur, because if it does, we have failed to unregister
  // or failed to clean up the map after unregistering the accelerator.
  CHECK(iter != accelerator_map_.end());

  iter->second->OnKeyPressed(accelerator);
}

}  // namespace ui
