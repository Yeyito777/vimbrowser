// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/preloading/prefetch/prefetch_params.h"

#include "content/browser/preloading/prefetch/prefetch_type.h"
#include "content/browser/preloading/preloading_trigger_type_impl.h"

namespace content {

base::TimeDelta PrefetchTimeoutDuration() {
  return base::Milliseconds(10 * 1000);
}

size_t PrefetchMainframeBodyLengthLimit() {
  return 1024 * 5 * 1024;
}

bool PrefetchStartsSpareRenderer() {
  return true;
}

base::TimeDelta PrefetchContainerDefaultTtlInPrefetchService() {
  // A value of 0 or less, indicates that |PrefetchService| should keep the
  // prefetch forever.
  return base::Seconds(10 * 60);
}

base::TimeDelta PrefetchCacheableDuration() {
  return base::Seconds(300);
}

base::TimeDelta PrefetchBlockUntilHeadTimeout(
    const PrefetchType& prefetch_type) {
  switch (prefetch_type.GetEagerness()) {
    case blink::mojom::SpeculationEagerness::kImmediate:
    case blink::mojom::SpeculationEagerness::kEager:
      return base::Seconds(1);
    case blink::mojom::SpeculationEagerness::kModerate:
    case blink::mojom::SpeculationEagerness::kConservative:
      return base::TimeDelta();
  }
}

size_t GetPrefetchDataPipeTeeBodySizeLimit() {
  return static_cast<size_t>(4194304);
}

}  // namespace content
