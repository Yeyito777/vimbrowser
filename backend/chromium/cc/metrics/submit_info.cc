// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cc/metrics/submit_info.h"

namespace cc {

SubmitInfo::SubmitInfo(uint32_t frame_token,
                       base::TimeTicks time,
                       bool checkerboarded_needs_raster,
                       bool checkerboarded_needs_record)
    : frame_token(frame_token),
      time(time),
      checkerboarded_needs_raster(checkerboarded_needs_raster),
      checkerboarded_needs_record(checkerboarded_needs_record) {}

SubmitInfo::SubmitInfo(uint32_t frame_token, base::TimeTicks time)
    : frame_token(frame_token), time(time) {}

SubmitInfo::SubmitInfo() = default;

SubmitInfo::SubmitInfo(SubmitInfo&& other) = default;
SubmitInfo& SubmitInfo::operator=(SubmitInfo&& other) = default;

SubmitInfo::~SubmitInfo() = default;

}  // namespace cc
