// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: enable_click_to_call=false. The context menu and the external
// protocol handler still call these helpers; never offer click-to-call.

#include "chrome/browser/sharing/click_to_call/click_to_call_utils.h"

bool ShouldOfferClickToCallForURL(content::BrowserContext* browser_context,
                                  const GURL& url) {
  return false;
}

std::optional<std::string> ExtractPhoneNumberForClickToCall(
    content::BrowserContext* browser_context,
    const std::string& selection_text) {
  return std::nullopt;
}

bool IsUrlSafeForClickToCall(const GURL& url) {
  return false;
}
