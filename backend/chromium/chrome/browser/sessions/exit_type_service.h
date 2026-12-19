// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_SESSIONS_EXIT_TYPE_SERVICE_H_
#define CHROME_BROWSER_SESSIONS_EXIT_TYPE_SERVICE_H_

#include "base/memory/raw_ptr.h"
#include "components/keyed_service/core/keyed_service.h"

class Profile;

enum class ExitType {
  // Chrome was shutdown cleanly.
  kClean,

  // Shutdown was forced by the OS. On some OS's (such as Windows) this causes
  // chrome to shutdown differently.
  kForcedShutdown,

  kCrashed,
};

// The previous exit controls session-only cookie recovery. The shell owns
// restoring tabs, so there is no browser window or crash dialog to wait for.
class ExitTypeService : public KeyedService {
 public:
  explicit ExitTypeService(Profile* profile);
  ExitTypeService(const ExitTypeService&) = delete;
  ExitTypeService& operator=(const ExitTypeService&) = delete;
  ~ExitTypeService() override;

  // Returns the ExitTypeService for the specified profile. This returns
  // null for non-regular profiles.
  static ExitTypeService* GetInstanceForProfile(Profile* profile);

  static ExitType GetLastSessionExitType(Profile* profile);

  // Sets the ExitType for the profile. This may be invoked multiple times
  // during shutdown; only the first such change (the transition from
  // ExitType::kCrashed to one of the other values) is written to prefs, any
  // later calls are ignored.
  //
  // NOTE: this is invoked internally on a normal shutdown, but is public so
  // that it can be invoked when the user logs out/powers down (WM_ENDSESSION),
  // or to handle backgrounding/foregrounding on mobile.
  void SetCurrentSessionExitType(ExitType exit_type);

  ExitType last_session_exit_type() const { return last_session_exit_type_; }

 private:
  const raw_ptr<Profile> profile_;
  const ExitType last_session_exit_type_;
  ExitType current_session_exit_type_ = ExitType::kCrashed;
};

#endif  // CHROME_BROWSER_SESSIONS_EXIT_TYPE_SERVICE_H_
