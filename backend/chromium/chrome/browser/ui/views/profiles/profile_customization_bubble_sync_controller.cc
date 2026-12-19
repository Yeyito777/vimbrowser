// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/profiles/profile_customization_bubble_sync_controller.h"

#include "base/check_deref.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search/background/ntp_custom_background_service.h"
#include "chrome/browser/search/background/ntp_custom_background_service_factory.h"
#include "chrome/browser/sync/sync_service_factory.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/signin/signin_view_controller.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "chrome/browser/ui/views/profiles/avatar_toolbar_button.h"
#include "components/sync/service/sync_service.h"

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

