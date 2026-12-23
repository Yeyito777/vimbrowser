// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_CSS_RESOLVER_STYLE_SHARING_CACHE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_CSS_RESOLVER_STYLE_SHARING_CACHE_H_

#include <array>

#include "third_party/blink/renderer/core/style/computed_style.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/heap/visitor.h"

namespace blink {

// Finds a finished ComputedStyle that another element can use as is.
//
// The matched properties cache already lets elements share style groups, but
// each element still gets its own ComputedStyle, and the page shader detaches
// several of those groups again. This cache is keyed on the storage of a style
// just before the shader runs. The slot only selects a candidate. A match
// needs every group pointer and every bit of the source to be the same.
//
// The slots are weak. A shared style owns its source, so a candidate can never
// be compared to a group whose address has been reused.
class StyleSharingCache final : public GarbageCollected<StyleSharingCache> {
 public:
  struct Slot {
    DISALLOW_NEW();

   public:
    void Trace(Visitor* visitor) const { visitor->Trace(style); }

    unsigned hash = 0;
    WeakMember<const ComputedStyle> style;
  };

  Slot& SlotFor(unsigned hash) { return slots_[hash % kSlotCount]; }

  void Clear() {
    for (Slot& slot : slots_) {
      slot.hash = 0;
      slot.style = nullptr;
    }
  }

  void Trace(Visitor* visitor) const {
    for (const Slot& slot : slots_) {
      visitor->Trace(slot);
    }
  }

 private:
  static constexpr unsigned kSlotCount = 256;
  std::array<Slot, kSlotCount> slots_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_CSS_RESOLVER_STYLE_SHARING_CACHE_H_
