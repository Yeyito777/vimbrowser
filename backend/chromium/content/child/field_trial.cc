// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/child/field_trial.h"

#include <memory>

#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/metrics/field_trial.h"
#include "base/no_destructor.h"
#include "content/public/common/content_switch_dependent_feature_overrides.h"

namespace content {

void InitializeFieldTrialAndFeatureList() {
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();

  static base::NoDestructor<base::FieldTrialList> trials;
  auto feature_list = std::make_unique<base::FeatureList>();
  base::FieldTrialList::InitializeChildFeatures(command_line,
                                                feature_list.get());
  // Child-specific switches can still supply defaults for unset features.
  feature_list->RegisterExtraFeatureOverrides(
      GetSwitchDependentFeatureOverrides(command_line));
  base::FeatureList::SetInstance(std::move(feature_list));
}

}  // namespace content
