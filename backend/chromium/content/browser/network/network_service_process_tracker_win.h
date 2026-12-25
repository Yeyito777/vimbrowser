// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_NETWORK_NETWORK_SERVICE_PROCESS_TRACKER_WIN_H_
#define CONTENT_BROWSER_NETWORK_NETWORK_SERVICE_PROCESS_TRACKER_WIN_H_

#include "content/common/content_export.h"

namespace base {
class Process;
class TimeDelta;
}  // namespace base

namespace content {

// Allow tests to override how long the Network Service's process handle is kept
// alive after it goes away.
class CONTENT_EXPORT ScopedKeepOldProcessHandlePeriodForTesting {
 public:
  explicit ScopedKeepOldProcessHandlePeriodForTesting(base::TimeDelta duration);

  // Not copyable or assignable.
  ScopedKeepOldProcessHandlePeriodForTesting(
      const ScopedKeepOldProcessHandlePeriodForTesting&) = delete;
  ScopedKeepOldProcessHandlePeriodForTesting& operator=(
      const ScopedKeepOldProcessHandlePeriodForTesting&) = delete;

  ~ScopedKeepOldProcessHandlePeriodForTesting();
};

}  // namespace content

#endif  // CONTENT_BROWSER_NETWORK_NETWORK_SERVICE_PROCESS_TRACKER_WIN_H_
