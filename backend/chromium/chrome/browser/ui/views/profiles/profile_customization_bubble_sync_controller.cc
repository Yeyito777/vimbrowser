// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/profiles/profile_customization_bubble_sync_controller.h"

#include "base/check_deref.h"

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// static
bool ProfileCustomizationBubbleSyncController::CanThemeSyncStart(
    Profile* profile) {
  return {};
}

ProfileCustomizationBubbleSyncController::
    ProfileCustomizationBubbleSyncController(BrowserWindowInterface* bwi,
                                             Profile* profile)
    : bwi_(CHECK_DEREF(bwi)), profile_(CHECK_DEREF(profile)) {}

ProfileCustomizationBubbleSyncController::
    ~ProfileCustomizationBubbleSyncController() {
  NOTREACHED();
}

void ProfileCustomizationBubbleSyncController::ShowOnSyncFailedOrDefaultTheme(
    SkColor suggested_profile_color) {}

void ProfileCustomizationBubbleSyncController::
    ShowOnSyncFailedOrDefaultThemeForTesting(
        SkColor suggested_profile_color,
        ShowBubbleCallback show_bubble_callback_testing_override,
        syncer::SyncService* sync_service_testing_override,
        ThemeService* theme_service_testing_override,
        NtpCustomBackgroundService*
            ntp_custom_background_service_testing_override) {}

bool ProfileCustomizationBubbleSyncController::IsWaitingForTheme() const {
  return {};
}

void ProfileCustomizationBubbleSyncController::
    ShowOnSyncFailedOrDefaultThemeInternal(
        SkColor suggested_profile_color,
        ShowBubbleCallback show_bubble_callback,
        syncer::SyncService* sync_service,
        ThemeService* theme_service,
        NtpCustomBackgroundService* ntp_custom_background_service) {}

void ProfileCustomizationBubbleSyncController::OnSyncedThemeReady(
    SkColor suggested_profile_color,
    ThemeService* theme_service,
    NtpCustomBackgroundService* ntp_custom_background_service,
    ProfileCustomizationSyncedThemeWaiter::Outcome outcome) {}

void ProfileCustomizationBubbleSyncController::ApplyDefaultColorAndShowBubble(
    SkColor suggested_profile_color,
    ThemeService* theme_service) {}

void ProfileCustomizationBubbleSyncController::MaybeInvokeCallback(
    Outcome outcome) {}

