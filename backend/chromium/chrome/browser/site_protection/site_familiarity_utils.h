// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_SITE_PROTECTION_SITE_FAMILIARITY_UTILS_H_
#define CHROME_BROWSER_SITE_PROTECTION_SITE_FAMILIARITY_UTILS_H_

#include <optional>

#include "components/content_settings/browser/ui/javascript_optimizer_setting.h"
#include "components/content_settings/core/common/content_settings.h"

class Profile;

namespace content {
class WebContents;
}  // namespace content

namespace site_protection {

// Returns whether v8-optimizations are disabled by default on sites which are
// unfamiliar to the user. Site familiarity is computed using a heuristic based
// on the user's navigation history and the safe-browsing
// high-confidence-allowlist.
bool AreV8OptimizationsDisabledOnUnfamiliarSites(Profile* profile);

// Returns whether the mode that enables blocking V8 optimizations on unfamiliar
// sites can be selected by the profile.
bool CanEnableBlockingJavascriptOptimizersForUnfamiliarSites(Profile* profile);

// Computes the default Javascript-Optimizer setting. Ignores content-setting
// exceptions.
content_settings::JavascriptOptimizerSetting
ComputeDefaultJavascriptOptimizerSetting(Profile* profile);

// Checks if V8 optimizations are disabled in the renderer process of the given
// WebContents. Returns nullopt if the web_contents or the associated renderer
// process are not available.
std::optional<bool> AreV8OptimizationsDisabled(
    content::WebContents* web_contents);

}  // namespace site_protection

#endif  // CHROME_BROWSER_SITE_PROTECTION_SITE_FAMILIARITY_UTILS_H_
