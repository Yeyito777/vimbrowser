// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/first_run/first_run.h"

#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_switches.h"

namespace {

// Get the file path of the first run sentinel; returns false on failure.
bool GetFirstRunSentinelFilePath(base::FilePath* path) {
  base::FilePath user_data_dir;
  if (!base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir))
    return false;
  *path = user_data_dir.Append(chrome::kFirstRunSentinel);
  return true;
}

// Creates the first run sentinel file unless it exists.
void CreateSentinel() {
  if (GetFirstRunSentinelFilePath(&first_run_sentinel) &&
      !base::PathExists(first_run_sentinel)) {
    base::WriteFile(first_run_sentinel, "");
// Returns true if the sentinel file exists (or the path cannot be obtained).
bool IsFirstRunSentinelPresent() {
  base::FilePath sentinel;
  return !GetFirstRunSentinelFilePath(&sentinel) || base::PathExists(sentinel);
}

}  // namespace

namespace first_run {

bool IsChromeFirstRun() {
  static const bool is_first_run = [] {
    const base::CommandLine* command_line =
        base::CommandLine::ForCurrentProcess();
    return command_line->HasSwitch(switches::kForceFirstRun) ||
           (!IsFirstRunSentinelPresent() &&
            !command_line->HasSwitch(switches::kNoFirstRun));
  }();
  return is_first_run;
}

void CreateSentinelIfNeeded() {
  base::FilePath sentinel;
  if (IsChromeFirstRun() && GetFirstRunSentinelFilePath(&sentinel) &&
      !base::PathExists(sentinel)) {
    base::WriteFile(sentinel, "");
    CreateSentinel();
  }
}

}  // namespace first_run
