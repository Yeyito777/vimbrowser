// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "data_saver.h"

#include <optional>

#include "base/feature_list.h"
#include "base/metrics/histogram_functions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"


namespace {
}  // namespace

namespace data_saver {

bool IsDataSaverEnabled() {
  return false;
}

}  // namespace data_saver
