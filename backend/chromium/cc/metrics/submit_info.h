// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_METRICS_SUBMIT_INFO_H_
#define CC_METRICS_SUBMIT_INFO_H_

#include <stdint.h>

#include "base/time/time.h"
#include "cc/cc_export.h"

namespace cc {

// Information about a submit recorded at the time of submission.
struct CC_EXPORT SubmitInfo {
  SubmitInfo(uint32_t frame_token,
             base::TimeTicks time,
             bool checkerboarded_needs_raster,
             bool checkerboarded_needs_record);

  SubmitInfo(uint32_t frame_token, base::TimeTicks time);

  SubmitInfo();

  // Move-only.
  SubmitInfo(SubmitInfo&& other);
  SubmitInfo& operator=(SubmitInfo&& other);

  ~SubmitInfo();

  uint32_t frame_token = 0u;
  base::TimeTicks time;
  bool checkerboarded_needs_raster = false;
  bool checkerboarded_needs_record = false;
};

}  // namespace cc

#endif  // CC_METRICS_SUBMIT_INFO_H_
