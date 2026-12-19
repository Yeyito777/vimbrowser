// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PROFILES_DELETE_PROFILE_HELPER_H_
#define CHROME_BROWSER_PROFILES_DELETE_PROFILE_HELPER_H_

#include <memory>

#include "base/memory/raw_ref.h"

namespace base {
class FilePath;
}

class Profile;
class ProfileManager;
class ScopedProfileKeepAlive;

// Retires ephemeral profile data and finishes cleanup interrupted by a crash.
// The lifetime of the in-memory Profile is controlled by ProfileManager.
class DeleteProfileHelper {
 public:
  explicit DeleteProfileHelper(ProfileManager& profile_manager);

  ~DeleteProfileHelper();

  DeleteProfileHelper(const DeleteProfileHelper&) = delete;
  DeleteProfileHelper& operator=(const DeleteProfileHelper&) = delete;

  // Schedules an ephemeral profile at `profile_dir` for deletion. No new
  // profiles are created.
  void ScheduleEphemeralProfileForDeletion(
      const base::FilePath& profile_dir,
      std::unique_ptr<ScopedProfileKeepAlive> keep_alive);

  // Fail-safe cleanup methods called on startup to remove directories left
  // behind by a crash. These only perform disk operations and do not load the
  // profiles.
  // `CleanUpEphemeralProfiles()` nukes profiles marked as ephemeral in the
  // `ProfileAttributesStorage`.
  // `CleanUpDeletedProfiles()` nukes directories listed in the
  // `kProfilesDeleted` preference.
  void CleanUpEphemeralProfiles();
  void CleanUpDeletedProfiles();

 private:
  void OnLoadProfileForProfileDeletion(
      const base::FilePath& profile_dir,
      std::unique_ptr<ScopedProfileKeepAlive> keep_alive,
      Profile* profile);

  const raw_ref<ProfileManager>
      profile_manager_;  // Owns the `DeleteProfileHelper`.
};

#endif  // CHROME_BROWSER_PROFILES_DELETE_PROFILE_HELPER_H_
