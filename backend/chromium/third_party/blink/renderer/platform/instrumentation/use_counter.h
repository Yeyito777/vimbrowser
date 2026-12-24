// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_USE_COUNTER_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_USE_COUNTER_H_

#include "third_party/blink/public/mojom/use_counter/metrics/web_feature.mojom-blink-forward.h"
#include "third_party/blink/public/mojom/use_counter/metrics/webdx_feature.mojom-blink-forward.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"

namespace blink {

// TODO(yhirano): Remove this.
using WebFeature = mojom::WebFeature;
using WebDXFeature = mojom::blink::WebDXFeature;

// Definition for UseCounter features can be found in:
// third_party/blink/public/mojom/use_counter/metrics/web_feature.mojom and
// third_party/blink/public/mojom/use_counter/metrics/webdx_feature.mojom
//
// Upstream reports which of these features pages use to the browser process,
// which uploads them as usage statistics. Nothing is uploaded here and nothing
// else reads the counts, so counting a use does nothing and has no cost. The
// calls stay in the code they describe.
//
// Deprecated features are different: DevTools issues, the Reporting API and
// ReportingObserver show them to the page's author. They go through
// `CountDeprecation()`.
class UseCounter : public GarbageCollectedMixin {
 public:
  static void Count(const UseCounter*, mojom::WebFeature) {}
  static void Count(const UseCounter&, mojom::WebFeature) {}
  static void CountWebDXFeature(const UseCounter*, WebDXFeature) {}
  static void CountWebDXFeature(const UseCounter&, WebDXFeature) {}
  static void CountDeprecation(UseCounter* use_counter,
                               mojom::WebFeature feature) {
    if (use_counter) {
      use_counter->CountDeprecation(feature);
    }
  }

  UseCounter() = default;
  UseCounter(const UseCounter&) = delete;
  UseCounter& operator=(const UseCounter&) = delete;
  virtual ~UseCounter() = default;

  void CountUse(mojom::WebFeature) const {}
  void CountWebDXFeature(WebDXFeature) const {}

  // Reports a use of the given deprecated feature. Repeated calls are ignored.
  virtual void CountDeprecation(mojom::WebFeature feature) = 0;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_USE_COUNTER_H_
