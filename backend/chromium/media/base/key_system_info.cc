// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "media/base/key_system_info.h"

namespace media {

bool KeySystemInfo::UseAesDecryptor() const {
  return false;
}

}  // namespace media
