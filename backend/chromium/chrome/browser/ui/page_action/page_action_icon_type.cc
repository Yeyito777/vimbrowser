// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/page_action/page_action_icon_type.h"

bool IsPageActionMigrated(PageActionIconType page_action) {
  // Page actions on the new framework.
  switch (page_action) {
    case PageActionIconType::kGlic:
    case PageActionIconType::kLensOverlay:
    case PageActionIconType::kMemorySaver:
    case PageActionIconType::kTranslate:
    case PageActionIconType::kPwaInstall:
    case PageActionIconType::kPaymentsOfferNotification:
    case PageActionIconType::kContextualSidePanel:
    case PageActionIconType::kJsOptimizations:
    case PageActionIconType::kIndigo:
    case PageActionIconType::kRecordReplay:
    case PageActionIconType::kPriceInsights:
    case PageActionIconType::kDiscounts:
    case PageActionIconType::kIntentPicker:
    case PageActionIconType::kFileSystemAccess:
    case PageActionIconType::kManagePasswords:
    case PageActionIconType::kAutofillAddress:
    case PageActionIconType::kFind:
    case PageActionIconType::kCollaborationMessaging:
    case PageActionIconType::kClickToCall:
    case PageActionIconType::kReadingMode:
      return true;
    default:
      return false;
  }
}
