// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PERMISSIONS_REQUEST_TYPE_H_
#define COMPONENTS_PERMISSIONS_REQUEST_TYPE_H_

#include <optional>

#include "build/build_config.h"
#include "components/content_settings/core/common/content_settings_types.h"

namespace gfx {
struct VectorIcon;
}

namespace permissions {

// The type of the request that will be seen by the user. Values are only
// defined on the platforms where they are used and should be kept alphabetized.
enum class RequestType {
  kArSession,
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kCameraPanTiltZoom,
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kCameraStream,
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kCapturedSurfaceControl,
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kClipboard,
  kTopLevelStorageAccess,
  kDiskQuota,
  kFileSystemAccess,
  kGeolocation,
  kHandTracking,
  kIdentityProvider,
  kIdleDetection,
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kLocalFonts,
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kLocalNetwork,
  kLocalNetworkAccess,
  kLoopbackNetwork,
  kMicStream,
  kMidiSysex,
  kMultipleDownloads,
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_IOS)
  kNfcDevice,
#endif  // BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_IOS)
  kNotifications,
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kKeyboardLock,
  kPointerLock,
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_WIN)
  kProtectedMediaIdentifier,
#endif
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kRegisterProtocolHandler,
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kSensors,
  kStorageAccess,
  kVrSession,
#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kWebAppInstallation,
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
  kWindowManagement,
  kMaxValue = kWindowManagement
};

// On desktop, we use a vector icon.
typedef const gfx::VectorIcon& IconId;

std::optional<RequestType> ContentSettingsTypeToRequestTypeIfExists(
    ContentSettingsType content_settings_type);

std::optional<ContentSettingsType> RequestTypeToContentSettingsType(
    RequestType request_type);

// Returns whether confirmation chips can be displayed
bool IsConfirmationChipSupported(RequestType for_request_type);

#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)
#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_IOS)

}  // namespace permissions

#endif  // COMPONENTS_PERMISSIONS_REQUEST_TYPE_H_
