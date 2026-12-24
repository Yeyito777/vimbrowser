// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/modules/accessibility/aria_notification.h"

#include "ui/accessibility/ax_enums.mojom-blink.h"

namespace blink {

namespace {

ax::mojom::blink::AriaNotificationPriority AsEnum(
    const V8AriaNotifyPriority& priority) {
  switch (priority.AsEnum()) {
    case V8AriaNotifyPriority::Enum::kNormal:
      return ax::mojom::blink::AriaNotificationPriority::kNormal;
    case V8AriaNotifyPriority::Enum::kHigh:
      return ax::mojom::blink::AriaNotificationPriority::kHigh;
  }
  NOTREACHED();
}

}  // namespace

AriaNotification::AriaNotification(const String& announcement,
                                   const AriaNotificationOptions* options)
    : announcement_(announcement),
      priority_(AsEnum(options->priority())) {}

void AriaNotifications::Add(const String& announcement,
                            const AriaNotificationOptions* options) {
  notifications_.emplace_back(announcement, options);
}

}  // namespace blink
