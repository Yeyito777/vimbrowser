// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "media/base/audio_timestamp_helper.h"

#include <cmath>

#include "base/check_op.h"
#include "media/base/timestamp_constants.h"

namespace media {

AudioTimestampHelper::AudioTimestampHelper(int samples_per_second)
    : frame_count_(0) {
  CHECK_GT(samples_per_second, 0);
  double fps = samples_per_second;
  microseconds_per_frame_ = base::Time::kMicrosecondsPerSecond / fps;
}

void AudioTimestampHelper::SetBaseTimestamp(base::TimeDelta base_timestamp) {
  base_timestamp_ = base_timestamp;
  frame_count_ = 0;
}

void AudioTimestampHelper::AddFrames(int frame_count) {
  CHECK_GE(frame_count, 0);
  CHECK(base_timestamp_);
  frame_count_ += frame_count;
}

base::TimeDelta AudioTimestampHelper::GetTimestamp() const {
  return ComputeTimestamp(frame_count_);
}

base::TimeDelta AudioTimestampHelper::GetFrameDuration(int frame_count) const {
  CHECK_GE(frame_count, 0);
  base::TimeDelta current_timestamp = GetTimestamp();
  base::TimeDelta end_timestamp = ComputeTimestamp(frame_count_ + frame_count);

  if ((current_timestamp.is_min() && end_timestamp.is_min()) ||
      (current_timestamp.is_max() && end_timestamp.is_max())) {
    return base::TimeDelta();
  }

  return end_timestamp - current_timestamp;
}

void AudioTimestampHelper::Reset() {
  base_timestamp_.reset();
  frame_count_ = 0;
}

base::TimeDelta AudioTimestampHelper::ComputeTimestamp(
    int64_t frame_count) const {
  CHECK_GE(frame_count, 0);
  CHECK(base_timestamp_);
  double frames_us = microseconds_per_frame_ * frame_count;
  return *base_timestamp_ + base::Microseconds(frames_us);
}

}  // namespace media
