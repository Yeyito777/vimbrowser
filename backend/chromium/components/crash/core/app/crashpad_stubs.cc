// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: built instead of crashpad.cc/crashpad_linux.cc when
// vimbrowser_crashpad=false. vimbrowser never shipped a crash_reporter.cfg, so
// CEF never started Crashpad and nothing was ever captured or uploaded; these
// no-ops keep the callers linking without the Crashpad client, handler,
// minidump and snapshot libraries. A crash still prints base's in-process
// stack dump to stderr.

#include "components/crash/core/app/crashpad.h"

namespace crash_reporter {

bool InitializeCrashpad(bool initial_client, const std::string& process_type) {
  return false;
}

void DestroyCrashpadClient() {}

void SetUploadConsent(bool consent) {}

void DumpWithoutCrashing() {}

#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_ANDROID)
void CrashWithoutDumping(const std::string& message) {
  __builtin_trap();
}
#endif

void GetReports(std::vector<Report>* reports) {
  reports->clear();
}

void RequestSingleCrashUpload(const std::string& local_id) {}

std::optional<base::FilePath> GetCrashpadDatabasePath() {
  return std::nullopt;
}

void ClearReportsBetween(const base::Time& begin, const base::Time& end) {}

void GetReportsImpl(std::vector<Report>* reports) {
  reports->clear();
}

void RequestSingleCrashUploadImpl(const std::string& local_id) {}

base::FilePath::StringType::const_pointer GetCrashpadDatabasePathImpl() {
  return nullptr;
}

void ClearReportsBetweenImpl(time_t begin, time_t end) {}

#if BUILDFLAG(IS_MAC)
void DumpProcessWithoutCrashing(task_t task_port) {}
#endif

#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS)
void SetFirstChanceExceptionHandler(bool (*handler)(int, siginfo_t*, void*)) {}

bool GetHandlerSocket(int* sock, pid_t* pid) {
  return false;
}
#endif

}  // namespace crash_reporter
