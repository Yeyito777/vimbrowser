// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_NETWORK_PROFILE_BUBBLE_H_
#define CHROME_BROWSER_UI_NETWORK_PROFILE_BUBBLE_H_

class BrowserWindowInterface;
class Profile;

namespace base {
class FilePath;
}

namespace user_prefs {
class PrefRegistrySyncable;
}

// This class will try to detect if the profile is on a network share and if
// this is the case notify the user with an info bubble.
class NetworkProfileBubble {
 public:
  enum MetricNetworkedProfileCheck {
    // Check was suppressed by command line flag.
    METRIC_CHECK_SUPPRESSED,
    // WTSQuerySessionInformation call failed.
    METRIC_CHECK_FAILED,
    // Checking if profile dir is on a network share failed.
    METRIC_CHECK_IO_FAILED,

    // Profile on a network share detected.
    METRIC_PROFILE_ON_NETWORK,
    // Profile not on a network share detected.
    METRIC_PROFILE_NOT_ON_NETWORK,

    // Check was suppressed because of remote session.
    METRIC_REMOTE_SESSION,

    // User has clicked learn more on the notification bubble.
    METRIC_LEARN_MORE_CLICKED,
    // User has clicked OK on the notification bubble.
    METRIC_ACKNOWLEDGED,

    METRIC_NETWORKED_PROFILE_CHECK_SIZE  // Must be the last.
  };

  NetworkProfileBubble() = delete;
  NetworkProfileBubble(const NetworkProfileBubble&) = delete;
  NetworkProfileBubble& operator=(const NetworkProfileBubble&) = delete;

  // Register the pref that controls whether the bubble should be shown anymore.
  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

 private:
  // Set to true once the notification check has been performed to avoid showing
  // the notification more than once per browser run.
  // This flag is not thread-safe and should only be accessed on the UI thread!
  static bool notification_shown_;
};

#endif  // CHROME_BROWSER_UI_NETWORK_PROFILE_BUBBLE_H_
