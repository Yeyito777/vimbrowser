// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/public/browser/media_device_id.h"

#include <algorithm>

#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "content/browser/media/media_devices_util.h"
#include "content/public/browser/browser_thread.h"
#include "media/audio/audio_device_description.h"
#include "third_party/blink/public/common/mediastream/media_device_id.h"

namespace content {

bool IsValidDeviceId(const std::string& device_id) {
  return blink::IsValidMediaDeviceId(device_id);
}

}  // namespace content
