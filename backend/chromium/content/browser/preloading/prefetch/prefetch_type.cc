// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/preloading/prefetch/prefetch_type.h"

#include "base/check.h"
#include "content/browser/preloading/prefetch/prefetch_params.h"

namespace content {

PrefetchType::PrefetchType(PreloadingTriggerType trigger_type,
                           bool use_prefetch_proxy,
                           blink::mojom::SpeculationEagerness eagerness)
    : trigger_type_(trigger_type),
      use_prefetch_proxy_(use_prefetch_proxy),
      eagerness_(eagerness) {}

void PrefetchType::SetProxyBypassedForTest() {
  DCHECK(use_prefetch_proxy_);
  proxy_bypassed_for_testing_ = true;
}

}  // namespace content
