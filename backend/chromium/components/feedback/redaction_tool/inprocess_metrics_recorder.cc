// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/feedback/redaction_tool/inprocess_metrics_recorder.h"

#include <string_view>

#include "base/metrics/histogram_macros.h"

namespace {
constexpr char kTimeSpentRedactingHistogram[] =
    "Feedback.RedactionTool.TimeSpentRedacting";
}

namespace redaction {

std::unique_ptr<RedactionToolMetricsRecorder>
RedactionToolMetricsRecorder::Create() {
  return std::make_unique<InprocessMetricsRecorder>();
}

std::string_view
RedactionToolMetricsRecorder::GetTimeSpentRedactingHistogramNameForTesting() {
  return kTimeSpentRedactingHistogram;
}

}  // namespace redaction
