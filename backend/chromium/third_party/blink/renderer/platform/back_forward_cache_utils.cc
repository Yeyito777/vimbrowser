// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/back_forward_cache_utils.h"

#include "third_party/blink/renderer/platform/runtime_enabled_features.h"

namespace blink {

bool IsInflightNetworkRequestBackForwardCacheSupportEnabled() {
  // TODO(rakina): Remove BackForwardCache from RuntimeEnabledFeatures and move
  // features::kBackForwardCache and BackForwardCacheMemoryControls from
  // content/ to blink/public, so that we can combine this check with the checks
  // in content/.
  return RuntimeEnabledFeatures::BackForwardCacheEnabled();
}

}  // namespace blink
