// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "media/audio/audio_io.h"
#include <algorithm>

namespace media {

// static
base::TimeDelta AudioOutputStream::BoundedDelay(base::TimeDelta delay) {
  return std::clamp(delay, base::Seconds(0), base::Seconds(10));
}

}  // namespace media
