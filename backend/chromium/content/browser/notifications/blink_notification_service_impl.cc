// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/notifications/blink_notification_service_impl.h"

#include <memory>
#include <utility>
#include <vector>

#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "third_party/blink/public/common/notifications/platform_notification_data.h"
#include "third_party/blink/public/mojom/permissions/permission_status.mojom.h"

namespace content {

// static
void BlinkNotificationServiceImpl::Create(
    mojo::PendingReceiver<blink::mojom::NotificationService> receiver) {
  mojo::MakeSelfOwnedReceiver(std::make_unique<BlinkNotificationServiceImpl>(),
                              std::move(receiver));
}

void BlinkNotificationServiceImpl::GetPermissionStatus(
    GetPermissionStatusCallback callback) {
  std::move(callback).Run(blink::mojom::PermissionStatus::DENIED);
}

void BlinkNotificationServiceImpl::DisplayPersistentNotification(
    int64_t service_worker_registration_id,
    const blink::PlatformNotificationData& platform_notification_data,
    const blink::NotificationResources& notification_resources,
    DisplayPersistentNotificationCallback callback) {
  std::move(callback).Run(
      blink::mojom::PersistentNotificationError::INTERNAL_ERROR);
}

void BlinkNotificationServiceImpl::GetNotifications(
    int64_t service_worker_registration_id,
    const std::string& filter_tag,
    bool include_triggered,
    GetNotificationsCallback callback) {
  std::move(callback).Run(std::vector<std::string>(),
                          std::vector<blink::PlatformNotificationData>());
}

}  // namespace content
