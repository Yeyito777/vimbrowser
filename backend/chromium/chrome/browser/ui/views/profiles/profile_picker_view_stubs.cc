// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: the profile picker window (and the sign-in flows it hosts) is
// not built. CEF manages profiles itself, so the picker is never shown; these
// are the static entry points the rest of Chrome still calls. With no picker
// open, the original implementations were no-ops too.

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/profiles/profile_picker.h"

// static
void ProfilePicker::Show(Params&& params) {}

// static
void ProfilePicker::SwitchToSignIn(
    ProfilePicker::ProfileInfo profile_info,
    base::OnceCallback<void(bool)> switch_finished_callback) {}

// static
void ProfilePicker::SwitchToReauth(
    Profile* profile,
    base::OnceCallback<void(bool)> switch_finished_callback,
    base::OnceCallback<void(const ForceSigninUIError&)> on_error_callback) {}

// static
void ProfilePicker::SwitchToSignedOutPostIdentityFlow(
    std::optional<SkColor> profile_color) {}

// static
void ProfilePicker::PickProfile(
    const base::FilePath& profile_path,
    ProfilePickingArgs args,
    base::OnceCallback<void(bool)> pick_profile_complete_callback) {}

// static
void ProfilePicker::CancelSignInFlow() {}

// static
base::FilePath ProfilePicker::GetPickerProfilePath() {
  return ProfileManager::GetSystemProfilePath();
}

// static
void ProfilePicker::Hide() {}

// static
bool ProfilePicker::IsOpen() {
  return false;
}

// static
bool ProfilePicker::IsFirstRunOpen() {
  return false;
}

// static
bool ProfilePicker::IsActive() {
  return false;
}
