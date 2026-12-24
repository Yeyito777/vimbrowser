// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/permissions/system/system_permission_settings.h"

#include <map>
#include <memory>
#include <utility>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_deref.h"
#include "base/no_destructor.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/global_features.h"
#include "chrome/browser/permissions/system/platform_handle.h"

namespace system_permission_settings {

namespace {

PlatformHandle* GetPlatformHandle() {
  return CHECK_DEREF(CHECK_DEREF(g_browser_process).GetFeatures())
      .system_permissions_platform_handle();
}

}  // namespace

// static
bool CanPrompt(ContentSettingsType type) {
  return GetPlatformHandle()->CanPrompt(type);
}

// static
bool IsDenied(ContentSettingsType type) {
  return GetPlatformHandle()->IsDenied(type);
}

// static
bool IsAllowed(ContentSettingsType type) {
  return GetPlatformHandle()->IsAllowed(type);
}

// static
void OpenSystemSettings(content::WebContents* web_contents,
                        ContentSettingsType type) {
  GetPlatformHandle()->OpenSystemSettings(web_contents, type);
}

// static
void Request(ContentSettingsType type,
             SystemPermissionResponseCallback callback) {
  GetPlatformHandle()->Request(type, std::move(callback));
}

// static
std::unique_ptr<ScopedObservation> Observe(
    SystemPermissionChangedCallback observer) {
  return GetPlatformHandle()->Observe(observer);
}

}  // namespace system_permission_settings
