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
