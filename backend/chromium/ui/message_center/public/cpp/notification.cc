// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/message_center/public/cpp/notification.h"

#include <map>
#include <memory>

#include "ui/color/color_provider.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/message_center/public/cpp/message_center_constants.h"
#include "ui/message_center/public/cpp/notification_delegate.h"
#include "ui/message_center/public/cpp/notification_types.h"


namespace message_center {

namespace {

unsigned g_next_serial_number = 0;


// Helpers ---------------------------------------------------------------------

gfx::Image DeepCopyImage(const gfx::Image& image) {
  return image.IsEmpty() ? gfx::Image()
                         : gfx::Image(image.AsImageSkia().DeepCopy());
}

}  // namespace

NotificationItem::NotificationItem(const std::u16string& title,
                                   const std::u16string& message,
                                   ui::ImageModel icon)
    : title_(title), message_(message) {
  if (icon.IsEmpty()) {
    return;
  }

  icon_.emplace(std::move(icon));
}

NotificationItem::NotificationItem() = default;

NotificationItem::NotificationItem(const NotificationItem& other) = default;

NotificationItem::NotificationItem(NotificationItem&& other) = default;

NotificationItem& NotificationItem::operator=(const NotificationItem& other) =
    default;

NotificationItem& NotificationItem::operator=(NotificationItem&& other) =
    default;

NotificationItem::~NotificationItem() = default;

ButtonInfo::ButtonInfo(const std::u16string& title) : title(title) {}

ButtonInfo::ButtonInfo(const gfx::VectorIcon* vector_icon,
                       const std::u16string& accessible_name)
    : vector_icon(vector_icon), accessible_name(accessible_name) {}

ButtonInfo::ButtonInfo() = default;

ButtonInfo::ButtonInfo(const ButtonInfo& other) = default;

ButtonInfo::ButtonInfo(ButtonInfo&& other) = default;

ButtonInfo& ButtonInfo::operator=(const ButtonInfo& other) = default;

ButtonInfo& ButtonInfo::operator=(ButtonInfo&& other) = default;

ButtonInfo::~ButtonInfo() = default;

RichNotificationData::RichNotificationData() : timestamp(base::Time::Now()) {}

RichNotificationData::RichNotificationData(const RichNotificationData& other) =
    default;

RichNotificationData::~RichNotificationData() = default;

Notification::Notification(NotificationType type,
                           const std::string& id,
                           const std::u16string& title,
                           const std::u16string& message,
                           const ui::ImageModel& icon,
                           const std::u16string& display_source,
                           const GURL& origin_url,
                           const NotifierId& notifier_id,
                           const RichNotificationData& optional_fields,
                           scoped_refptr<NotificationDelegate> delegate)
    : type_(type),
      id_(id),
      title_(title),
      message_(message),
      icon_(icon),
      display_source_(display_source),
      origin_url_(origin_url),
      notifier_id_(notifier_id),
      optional_fields_(optional_fields),
      serial_number_(g_next_serial_number++),
      delegate_(std::move(delegate)) {}

Notification::Notification(scoped_refptr<NotificationDelegate> delegate,
                           const Notification& other)
    : Notification(other) {
  delegate_ = delegate;
}

Notification::Notification(const std::string& id, const Notification& other)
    : Notification(other) {
  id_ = id;
}

Notification::Notification(const Notification& other) = default;

Notification::Notification(Notification&& other) = default;

Notification& Notification::operator=(const Notification& other) = default;

Notification& Notification::operator=(Notification&& other) = default;

Notification::~Notification() = default;

// static
std::unique_ptr<Notification> Notification::DeepCopy(
    const Notification& notification,
    const ui::ColorProvider* color_provider,
    bool include_body_image,
    bool include_small_image,
    bool include_icon_images) {
  std::unique_ptr<Notification> notification_copy =
      std::make_unique<Notification>(notification);
  notification_copy->set_icon(ui::ImageModel::FromImageSkia(
      notification_copy->icon().Rasterize(color_provider)));
  notification_copy->SetImage(include_body_image
                                  ? DeepCopyImage(notification_copy->image())
                                  : gfx::Image());
  notification_copy->SetSmallImage(
      include_small_image ? DeepCopyImage(notification_copy->small_image())
                          : gfx::Image());
  for (size_t i = 0; i < notification_copy->buttons().size(); i++) {
    notification_copy->SetButtonIcon(
        i, include_icon_images
               ? DeepCopyImage(notification_copy->buttons()[i].icon)
               : gfx::Image());
  }
  return notification_copy;
}

void Notification::SetButtonIcon(size_t index, const gfx::Image& icon) {
  if (index >= optional_fields_.buttons.size()) {
    return;
  }
  optional_fields_.buttons[index].icon = icon;
}

void Notification::SetImage(const gfx::Image& image) {

  optional_fields_.image = image;
}

void Notification::SetSmallImage(const gfx::Image& image) {

  optional_fields_.small_image = image;
}

}  // namespace message_center
