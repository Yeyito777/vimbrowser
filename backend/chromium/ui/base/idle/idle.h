// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_BASE_IDLE_IDLE_H_
#define UI_BASE_IDLE_IDLE_H_

#include "base/callback_list.h"
#include "base/component_export.h"
#include "base/functional/callback.h"
#include "build/build_config.h"

namespace ui {

// For MacOSX, InitIdleMonitor needs to be called first to setup the monitor.
#if BUILDFLAG(IS_APPLE)
COMPONENT_EXPORT(UI_BASE_IDLE) void InitIdleMonitor();
#endif

// Checks synchronously if Idle state is IDLE_STATE_LOCKED.
COMPONENT_EXPORT(UI_BASE_IDLE) bool CheckIdleStateIsLocked();

}  // namespace ui

#endif  // UI_BASE_IDLE_IDLE_H_
