// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/webrtc_overrides/field_trial.h"

#include <string>
#include <string_view>

std::string WebRtcFieldTrials::Lookup(std::string_view trial_name) const {
  return std::string();
}
