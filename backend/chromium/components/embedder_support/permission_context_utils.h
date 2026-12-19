// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_EMBEDDER_SUPPORT_PERMISSION_CONTEXT_UTILS_H_
#define COMPONENTS_EMBEDDER_SUPPORT_PERMISSION_CONTEXT_UTILS_H_

#include "components/permissions/permission_manager.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace webrtc {
class MediaStreamDeviceEnumerator;
}  // namespace webrtc

namespace embedder_support {

// The device enumerator must outlive the camera permission context.
permissions::PermissionManager::PermissionContextMap
CreateDefaultPermissionContexts(
    content::BrowserContext* browser_context,
    const webrtc::MediaStreamDeviceEnumerator* device_enumerator);

}  // namespace embedder_support

#endif  // COMPONENTS_EMBEDDER_SUPPORT_PERMISSION_CONTEXT_UTILS_H_
