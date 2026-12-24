// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_AURA_EXTRA_WINDOW_POSITION_IN_ROOT_MONITOR_H_
#define UI_AURA_EXTRA_WINDOW_POSITION_IN_ROOT_MONITOR_H_

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "ui/aura_extra/aura_extra_export.h"

namespace aura {
class Window;
}

namespace aura_extra {

// WindowPositionInRootMonitor notifies a callback any time the position of a
// window, relative to the root, changes. Changes are only sent when attached
// to a valid root.
class AURA_EXTRA_EXPORT WindowPositionInRootMonitor {
 public:
  WindowPositionInRootMonitor(aura::Window* window,
                              base::RepeatingClosure callback);

  WindowPositionInRootMonitor(const WindowPositionInRootMonitor&) = delete;
  WindowPositionInRootMonitor& operator=(const WindowPositionInRootMonitor&) =
      delete;

  ~WindowPositionInRootMonitor();

 private:
  class Watcher;

  // Shared by all the monitors at or below the window.
  scoped_refptr<Watcher> watcher_;
  base::CallbackListSubscription subscription_;
};

}  // namespace aura_extra

#endif  // UI_AURA_EXTRA_WINDOW_POSITION_IN_ROOT_MONITOR_H_
