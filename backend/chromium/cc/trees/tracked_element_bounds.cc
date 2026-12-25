// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cc/trees/tracked_element_bounds.h"

#include <sstream>
#include <utility>
#include <vector>

#include "base/no_destructor.h"
#include "base/strings/string_util.h"

namespace cc {
const TrackedElementBounds& TrackedElementBoundsEmpty() {
  static const base::NoDestructor<TrackedElementBounds> empty_bounds;
  return *empty_bounds;
}

}  // namespace cc
