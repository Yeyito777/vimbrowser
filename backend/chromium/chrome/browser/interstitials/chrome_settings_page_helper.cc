// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/interstitials/chrome_settings_page_helper.h"


#include "build/build_config.h"
#include "components/safe_browsing/buildflags.h"
#include "content/public/browser/web_contents.h"

#include "components/safe_browsing/core/common/safebrowsing_referral_methods.h"

namespace security_interstitials {

// static
std::unique_ptr<security_interstitials::SettingsPageHelper>
ChromeSettingsPageHelper::CreateChromeSettingsPageHelper() {
  return std::make_unique<security_interstitials::ChromeSettingsPageHelper>();
}

void ChromeSettingsPageHelper::OpenEnhancedProtectionSettings(
    content::WebContents* web_contents) const {
  // The shell has no Chrome settings page to open.
}

void ChromeSettingsPageHelper::OpenEnhancedProtectionSettingsWithIph(
    content::WebContents* web_contents,
    safe_browsing::SafeBrowsingSettingReferralMethod referral_method) const {
}


}  // namespace security_interstitials
