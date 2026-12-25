// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SECURITY_INTERSTITIALS_CORE_HTTPS_ONLY_MODE_METRICS_H_
#define COMPONENTS_SECURITY_INTERSTITIALS_CORE_HTTPS_ONLY_MODE_METRICS_H_

#include <cstddef>
#include "base/time/time.h"

namespace security_interstitials::https_only_mode {

// Recorded by the Site Engagement Heuristic logic, recording whether HFM should
// be enabled on a site due to its HTTP and HTTPS site engagement scores. Only
// recorded if the enabled/disabled state changes.
//
// These values are persisted to logs. Entries should not be renumbered and
// numeric values should never be reused. Values may be added to offer greater
// specificity in the future. Keep in sync with SiteEngagementHeuristicState
// in enums.xml.
enum class SiteEngagementHeuristicState {
  // HFM was not enabled and is now enabled on this site because its HTTPS score
  // is high and HTTP score is low.
  kEnabled = 0,
  // HFM was enabled and is now disabled on this site because its HTTPS score is
  // low or HTTP score is high.
  kDisabled = 1,

  kMaxValue = kDisabled,
};

// Stores the parameters to decide whether to show an interstitial for the
// current site.
// TODO(crbug.com/40937027): Consider making this a variant used to track which
// specific feature is being applied to simplify code reasoning elsewhere.
struct HttpInterstitialState {
  // Whether HTTPS-First Mode is enabled using the global UI toggle.
  bool enabled_by_pref = false;

  // Whether HTTPS-First Mode is enabled because the navigation is in Incognito
  // (when HFM-in-Incognito is enabled).
  bool enabled_by_incognito = false;

  // Whether HTTPS-First Mode is enabled for the current site due to the
  // site engagement heuristic.
  bool enabled_by_engagement_heuristic = false;

  // Whether HTTPS-First Mode is enabled because the user is in the Advanced
  // Protection program.
  bool enabled_by_advanced_protection = false;

  // Whether HTTPS-First Mode is enabled because the user's browsing pattern
  // is typically secure, i.e. they mainly visit HTTPS sites.
  bool enabled_by_typically_secure_browsing = false;

  // Whether HTTPS-First Mode is enabled in a balanced mode, which attempts to
  // warn when HTTPS can be expected to succeed, but not when it will likely
  // fail (e.g. to non-unique hostnames).
  bool enabled_in_balanced_mode = false;
};

// Recorded by the HTTPS-First Mode logic when showing the HTTPS-First Mode
// interstitial. Only one reason is recorded even though multiple flags may be
// true for the given navigation (e.g. Site Engagement + Advanced Protection).
//
// These values are persisted to logs. Entries should not be renumbered and
// numeric values should never be reused. Values may be added to offer greater
// specificity in the future. Keep in sync with HttpsFirstModeInterstitialReason
// in security/enums.xml.
enum class InterstitialReason {
  kUnknown = 0,
  // The interstitial was shown because the user enabled the UI pref.
  kPref = 1,
  // The interstitial was shown because the user is enrolled in Advanced
  // Protection, which enables HTTPS-First Mode.
  kAdvancedProtection = 2,
  // The interstitial was shown because of the Site Engagement heuristic.
  kSiteEngagementHeuristic = 3,
  // The interstitial was shown because of the Typically Secure User heuristic.
  kTypicallySecureUserHeuristic = 4,
  // The interstitial was shown because of HTTPS-First Mode in Incognito.
  kIncognito = 5,
  // The interstitial was shown because of HTTPS-First Balance Mode.
  kBalanced = 6,

  kMaxValue = kBalanced,
};

InterstitialReason GetInterstitialReason(
    const HttpInterstitialState& interstitial_state);

// Used for UKM. There is only a single BlockingResult per navigation.
enum class BlockingResult {
  kUnknown = 0,
  // An insecure HTTP request was intercepted.
  kInsecureRequest = 1,
  // An insecure HTTP request was permitted because no variant of
  // Ask-Before-HTTP prevented the navigation.
  kInsecureRequestPermitted = 2,
  // An insecure HTTP request was permitted because a user had previously
  // proceeded through a warning on this origin.
  kInsecureRequestAllowlisted = 3,
  // An insecure HTTP request caused a warning to show, and the user proceeded
  // through the warning.
  kInterstitialProceed = 4,
  // An insecure HTTP request caused a warning to show, and the user cancelled
  // the navigation.
  kInterstitialDontProceed = 5,
  // Append new items to the end of the list above; do not modify or replace
  // existing values. Comment out obsolete items.
  kMaxValue = kInterstitialDontProceed,
};

}  // namespace security_interstitials::https_only_mode

#endif  // COMPONENTS_SECURITY_INTERSTITIALS_CORE_HTTPS_ONLY_MODE_METRICS_H_
