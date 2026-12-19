// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/fullscreen/scoped_allow_fullscreen.h"

#include "third_party/blink/renderer/platform/wtf/wtf.h"

namespace blink {

bool ScopedAllowFullscreen::in_orientation_change_ = false;

ScopedAllowFullscreen::ScopedAllowFullscreen()
    : previous_(in_orientation_change_) {
  DCHECK(IsMainThread());
  in_orientation_change_ = true;
}

ScopedAllowFullscreen::~ScopedAllowFullscreen() {
  DCHECK(IsMainThread());
  in_orientation_change_ = previous_;
}

// static
bool ScopedAllowFullscreen::IsOrientationChange() {
  DCHECK(IsMainThread());
  return in_orientation_change_;
}

}  // namespace blink
