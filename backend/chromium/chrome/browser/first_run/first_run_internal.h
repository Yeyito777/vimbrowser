// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_FIRST_RUN_FIRST_RUN_INTERNAL_H_
#define CHROME_BROWSER_FIRST_RUN_FIRST_RUN_INTERNAL_H_

#include "build/build_config.h"

namespace base {
class FilePath;
}

namespace installer {
class InitialPreferences;
}

namespace first_run {


namespace internal {

// UMA enum for tracking import bookmarks from Initial Preferences on First
// Run results.
// These values are persisted to logs. Entries should not be
// renumbered and numeric values should never be reused.
//
// LINT.IfChange(FirstRunImportBookmarksResult)
enum class FirstRunImportBookmarksResult {
  // Bookmarks imported successfully.
  kSuccess = 0,

  // Import failed due to missing/malformed data.
  kInvalidDict = 1,

  // Import failed due to profile not supporting BookmarkModel.
  kInvalidProfile = 2,
  kMaxValue = kInvalidProfile,
};
// LINT.ThenChange(//tools/metrics/histograms/enums.xml:FirstRunImportBookmarksResult)

enum FirstRunState {
  FIRST_RUN_UNKNOWN,  // The state is not tested or set yet.
  FIRST_RUN_TRUE,
  FIRST_RUN_FALSE,
};

// -- Platform-specific functions --

// Returns the path for the initial preferences file.
base::FilePath InitialPrefsPath();

// Helper for IsChromeFirstRun. Exposed for testing.
FirstRunState DetermineFirstRunState(bool has_sentinel,
                                     bool force_first_run,
                                     bool no_first_run);

#if BUILDFLAG(IS_LINUX)
// Shows the EULA dialog if required. Returns true if the EULA is accepted
// or not required. Returns false if the EULA has not been accepted.
bool ShowEulaDialog();
#endif


}  // namespace internal
}  // namespace first_run

#endif  // CHROME_BROWSER_FIRST_RUN_FIRST_RUN_INTERNAL_H_
