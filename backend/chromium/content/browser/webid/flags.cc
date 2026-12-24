// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flags.h"

#include <optional>

#include "base/command_line.h"
#include "base/metrics/field_trial_params.h"
#include "content/common/features.h"
#include "content/public/common/content_features.h"
#include "content/public/common/content_switches.h"
#include "services/network/public/cpp/features.h"

namespace content::webid {

bool IsSameSiteLaxEnabled() {
  return base::FeatureList::IsEnabled(
      network::features::kSendSameSiteLaxForFedCM);
}

}  // namespace content::webid
