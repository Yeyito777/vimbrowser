// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SAFE_BROWSING_CORE_BROWSER_UTILS_BACKOFF_OPERATOR_H_
#define COMPONENTS_SAFE_BROWSING_CORE_BROWSER_UTILS_BACKOFF_OPERATOR_H_

#include "base/timer/timer.h"

namespace safe_browsing {

// This class is responsible for tracking and updating exponential backoff mode.
// This should be used for consumers who want to be able to throttle requests
// sent in cases where they are consistently failing. This class maintains the
// status of the failures and decides when backoff mode should be enabled.
class BackoffOperator {
 public:
  // |num_failures_to_enforce_backoff| = The number of consecutive failures
  // that trigger backoff mode.
  // |min_backoff_reset_duration_in_seconds| = The initial and minimum backoff
  // mode duration.
  // |max_backoff_reset_duration_in_seconds| = The maximum duration that backoff
  // mode can last.
  BackoffOperator(size_t num_failures_to_enforce_backoff,
                  size_t min_backoff_reset_duration_in_seconds,
                  size_t max_backoff_reset_duration_in_seconds);
  BackoffOperator(const BackoffOperator&) = delete;
  BackoffOperator& operator=(const BackoffOperator&) = delete;
  ~BackoffOperator();

  // Returns true if the backoff mode is currently enabled due to too many prior
  // errors. If this happens, the consumer is responsible for deciding what to
  // do instead of the main request.
  bool IsInBackoffMode() const;

  // Should be called by the consumer when a request fails. May initiate or
  // extend backoff. Returns whether backoff mode becomes enabled as a result of
  // the call into this function.
  bool ReportError();

  // Should be called by the consumer when the request succeeds. Resets error
  // count and ends backoff.
  void ReportSuccess();

  // Gets the remaining duration in the backoff mode. Returns 0 if it is
  // currently not in backoff mode.
  base::TimeDelta GetBackoffRemainingDuration();

 private:
  // Returns the duration of the next backoff. Starts at
  // |min_backoff_reset_duration_in_seconds_| and increases exponentially until
  // it reaches |max_backoff_reset_duration_in_seconds_|.
  size_t GetBackoffDurationInSeconds() const;

  // Resets the error count and ends backoff mode.
  void ResetFailures();
};

}  // namespace safe_browsing

#endif  // COMPONENTS_SAFE_BROWSING_CORE_BROWSER_UTILS_BACKOFF_OPERATOR_H_
