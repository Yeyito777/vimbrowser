// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/enterprise/browser/reporting/common_pref_names.h"

namespace enterprise_reporting {

// Boolean that indicates whether Chrome enterprise cloud reporting is enabled
// or not.
const char kCloudReportingEnabled[] =
    "enterprise_reporting.chrome_cloud_reporting";

// The state of the user security signals reporting feature.
const char kUserSecuritySignalsReporting[] =
    "enterprise_reporting.user_security_signals.enabled";

// Whether user security signal reports should be uploaded with cookies or not.
const char kUserSecurityAuthenticatedReporting[] =
    "enterprise_reporting.user_security_signals.authenticated";

// List of domains for which SaaS reporting is enabled for browser.
const char kSaasUsageDomainUrlsForBrowser[] =
    "enterprise_reporting.saas_usage.domain_urls_for_browser";

// List of domains for which SaaS reporting is enabled for profile.
const char kSaasUsageDomainUrlsForProfile[] =
    "enterprise_reporting.saas_usage.domain_urls_for_profile";

}  // namespace enterprise_reporting
