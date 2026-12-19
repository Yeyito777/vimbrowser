// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/webui/version/version_handler_helper.h"

#include <string_view>
#include <utility>
#include <vector>

#include "base/base_switches.h"
#include "base/metrics/field_trial.h"
#include "base/metrics/field_trial_list_including_low_anonymity.h"
#include "base/strings/string_util.h"
#include "components/variations/active_field_trials.h"
#include "components/variations/variations_command_line.h"

namespace version_ui {
namespace {

#if !defined(NDEBUG)
std::string GetActiveGroupNameAsString(
    const base::FieldTrial::ActiveGroup& group) {
  static const unsigned char kNonBreakingHyphenUTF8[] = {0xE2, 0x80, 0x91,
                                                         '\0'};
  static std::string_view kNonBreakingHyphenUTF8String(
      reinterpret_cast<const char*>(kNonBreakingHyphenUTF8));

  std::string result = group.trial_name + ":" + group.group_name;
  base::ReplaceChars(result, "-", kNonBreakingHyphenUTF8String, &result);
  return result;
}
#endif  // !defined(NDEBUG)

}  // namespace

base::ListValue GetVariationsList() {
  std::vector<std::string> variations;
  base::FieldTrial::ActiveGroups active_groups;
  // Include low anonymity trial groups in the version string, as it is only
  // displayed locally (and is useful for diagnostics purposes).
  base::FieldTrialListIncludingLowAnonymity::GetActiveFieldTrialGroups(
      &active_groups);

#if !defined(NDEBUG)
  for (const auto& group : active_groups) {
    variations.push_back(GetActiveGroupNameAsString(group));
  }
#else
  // In release mode, display the hashes only.
  variations::GetFieldTrialActiveGroupIdsAsStrings(std::string_view(),
                                                   active_groups, &variations);
#endif

  base::ListValue variations_list;
  for (std::string& variation : variations) {
    variations_list.Append(std::move(variation));
  }

  return variations_list;
}

std::string GetVariationsCommandLine() {
  return variations::VariationsCommandLine::GetForCurrentProcess().ToString();
}

}  // namespace version_ui
