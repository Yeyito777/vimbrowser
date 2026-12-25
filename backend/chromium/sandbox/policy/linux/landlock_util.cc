// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "sandbox/policy/linux/landlock_util.h"

#include <errno.h>

#include "base/logging.h"
#include "base/metrics/histogram_macros.h"
#include "sandbox/linux/services/syscall_wrappers.h"
#include "sandbox/linux/system_headers/linux_landlock.h"

namespace sandbox::policy {

namespace {
}  // namespace

void ReportLandlockStatus() {
  const int landlock_version =
      landlock_create_ruleset(nullptr, 0, LANDLOCK_CREATE_RULESET_VERSION);
  if (landlock_version <= 0) {
    const int err = errno;
    switch (err) {
      case ENOSYS: {
        DVLOG(1) << "Landlock not supported by the kernel.";
        break;
      }
      case EOPNOTSUPP: {
        DVLOG(1) << "Landlock supported by the kernel but disabled.";
        break;
      }
      default: {
        DVLOG(1) << "Could not determine Landlock state.";
      }
    }
  } else {
    DVLOG(1) << "Landlock enabled; Version " << landlock_version;
  }
}

}  // namespace sandbox::policy
