// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/features.h"

#include "base/task/sequence_manager/thread_controller.h"

namespace base::features {

void Init() {
  sequence_manager::internal::ThreadController::InitializeFeatures();
}

}  // namespace base::features
