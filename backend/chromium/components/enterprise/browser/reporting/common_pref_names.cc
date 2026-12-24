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

// Initially false, and flips to true when we fetch policies WITH the
// &profileid= query param.
//
// This is temporarily needed on iOS for the migration from no-profile-reporting
// to profile reporting, to avoid uploading failing reports and causing a spike
// in errors on the server side.
//
// TODO(crbug.com/385175028): Clean up and delete this pref after April 2026.
const char kPoliciesEverFetchedWithProfileId[] =
    "enterprise_reporting.policies_ever_fetched_with_profile_id";

// List of domains for which SaaS reporting is enabled for browser.
const char kSaasUsageDomainUrlsForBrowser[] =
    "enterprise_reporting.saas_usage.domain_urls_for_browser";

// List of domains for which SaaS reporting is enabled for profile.
const char kSaasUsageDomainUrlsForProfile[] =
    "enterprise_reporting.saas_usage.domain_urls_for_profile";

}  // namespace enterprise_reporting
