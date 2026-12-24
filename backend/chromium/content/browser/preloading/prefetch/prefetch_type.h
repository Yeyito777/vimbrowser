// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_PRELOADING_PREFETCH_PREFETCH_TYPE_H_
#define CONTENT_BROWSER_PRELOADING_PREFETCH_PREFETCH_TYPE_H_

#include "content/common/content_export.h"
#include "third_party/blink/public/mojom/speculation_rules/speculation_rules.mojom-shared.h"

namespace content {

enum class PreloadingTriggerType;

// The type of prefetch. This determines various details about how a prefetch is
// handled.
class CONTENT_EXPORT PrefetchType {
 public:
  PrefetchType(PreloadingTriggerType trigger_type,
               bool use_prefetch_proxy,
               blink::mojom::SpeculationEagerness eagerness);

  ~PrefetchType() = default;

  PrefetchType(const PrefetchType& prefetch_type) = default;
  PrefetchType& operator=(const PrefetchType& prefetch_type) = delete;

  bool operator==(const PrefetchType& rhs) const = default;

  PreloadingTriggerType trigger_type() const { return trigger_type_; }

  // Whether cross-origin prefetches of this type need to use the Prefetch
  // Proxy.
  bool IsProxyRequiredWhenCrossOrigin() const { return use_prefetch_proxy_; }

  // Returns the eagerness of the prefetch based on the speculation rules API.
  blink::mojom::SpeculationEagerness GetEagerness() const { return eagerness_; }

 private:
  const PreloadingTriggerType trigger_type_;
  const bool use_prefetch_proxy_;
  const blink::mojom::SpeculationEagerness eagerness_;
};

}  // namespace content

#endif  // CONTENT_BROWSER_PRELOADING_PREFETCH_PREFETCH_TYPE_H_
