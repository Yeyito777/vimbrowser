// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/first_run/first_run_internal.h"

namespace first_run {
namespace internal {

void ForceFirstRunDialogShownForTesting(bool shown) {}

void DoPostImportPlatformSpecificTasks() {
  // vimbrowser: no first-run dialog.
}

bool ShowPostInstallEULAIfNeeded(installer::InitialPreferences* install_prefs) {
  // The EULA is only handled on Windows and Linux.
  return true;
}

}  // namespace internal
}  // namespace first_run
