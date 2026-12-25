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
  kCameraPanTiltZoom,
  kCameraStream,
  kCapturedSurfaceControl,
  kClipboard,
  kTopLevelStorageAccess,
  kDiskQuota,
  kFileSystemAccess,
  kGeolocation,
  kHandTracking,
  kIdentityProvider,
  kIdleDetection,
  kLocalFonts,
  kLocalNetwork,
  kLocalNetworkAccess,
  kLoopbackNetwork,
  kMicStream,
  kMidiSysex,
  kMultipleDownloads,
  kNotifications,
  kKeyboardLock,
  kPointerLock,
  kRegisterProtocolHandler,
  kSensors,
  kStorageAccess,
  kVrSession,
  kWebAppInstallation,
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

}  // namespace permissions

#endif  // COMPONENTS_PERMISSIONS_REQUEST_TYPE_H_
