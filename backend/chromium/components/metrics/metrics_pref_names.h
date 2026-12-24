// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_METRICS_METRICS_PREF_NAMES_H_
#define COMPONENTS_METRICS_METRICS_PREF_NAMES_H_

#include "build/build_config.h"

namespace metrics {
namespace prefs {

// Alphabetical list of preference names specific to the metrics
// component.

// The metrics client GUID.
// Note: The name client_id2 is a result of creating
// new prefs to do a one-time reset of the previous values.
inline constexpr char kMetricsClientID[] = "user_experience_metrics.client_id2";

// A machine ID used to detect when underlying hardware changes. It is only
// stored locally and never transmitted in metrics reports.
inline constexpr char kMetricsMachineId[] =
    "user_experience_metrics.machine_id";

// Boolean that indicates a cloned install has been detected and the metrics
// client id and low entropy source should be reset.
inline constexpr char kMetricsResetIds[] =
    "user_experience_metrics.reset_metrics_ids";

#if BUILDFLAG(IS_ANDROID)
#endif  // BUILDFLAG(IS_ANDROID)

// For finding out whether metrics and crash reporting is enabled use the
// relevant embedder-specific subclass of MetricsServiceAccessor instead of
// reading this pref directly; see the comments on metrics_service_accessor.h.
// (NOTE: If within //chrome, use
// ChromeMetricsServiceAccessor::IsMetricsAndCrashReportingEnabled()).

// Boolean that specifies whether or not crash reporting and metrics reporting
// are sent over the network for analysis.
inline constexpr char kMetricsReportingEnabled[] =
    "user_experience_metrics.reporting_enabled";

// Preferences for cloned installs.

// The number of times the client has been reset due to cloned install.
inline constexpr char kClonedResetCount[] = "cloned_install.count";
// The first timestamp when we reset a cloned client’s client id. This is only
// set once. Attached to metrics reports forever thereafter.
inline constexpr char kFirstClonedResetTimestamp[] =
    "cloned_install.first_timestamp";
// The last timestamp the client is reset due to cloned install. This will be
// updated every time we reset the client due to cloned install.
inline constexpr char kLastClonedResetTimestamp[] =
    "cloned_install.last_timestamp";
// The start of the latest session during which the install was detected as
// cloned. Not to be mixed up with the metrics ID reset moment recorded in
// `kLastClonedResetTimestamp`, which requires a restart after the clone
// detection. This one is intended as a reference point to check whether some
// other event happened on the original machine or on the clone. This will be
// updated every time a cloned install is detected, and cleared alongside the
// other `cloned_install` prefs on UMA opt-out.
inline constexpr char kSessionStartTimestampForLastClonedDetection[] =
    "cloned_install.session_start_last_detection_timestamp";

// Preferences for recording stability logs.

// TODO(crbug.com/40194783): Remove this Local State pref once the new behavior
// launches on Android Chrome.
// True if the previous run of the program exited cleanly.
inline constexpr char kStabilityExitedCleanly[] =
    "user_experience_metrics.stability.exited_cleanly";

#if BUILDFLAG(IS_ANDROID)
#endif

// For measuring data use for throttling UMA log uploads on cellular.

// For supporting per-user collection on Chrome OS.

}  // namespace prefs
}  // namespace metrics

#endif  // COMPONENTS_METRICS_METRICS_PREF_NAMES_H_
