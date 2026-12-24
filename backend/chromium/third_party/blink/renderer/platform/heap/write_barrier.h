// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_WRITE_BARRIER_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_WRITE_BARRIER_H_

#include <stddef.h>

#include "base/compiler_specific.h"
#include "third_party/blink/renderer/platform/platform_export.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "v8/include/cppgc/heap-consistency.h"
#include "v8/include/cppgc/internal/pointer-policies.h"
#include "v8/include/cppgc/internal/write-barrier.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/trace-trait.h"

namespace blink {

// Write barriers for the garbage collected collections.
//
// The barriers are inlined into every place that adds an element or replaces a
// backing store. Like cppgc::Member they only check inline whether any heap
// needs barriers at all. Everything else, i.e. finding the heap of the written
// object, its marking state and the generational checks, is out of line and does
// not depend on the element type.
class PLATFORM_EXPORT WriteBarrier final {
  STATIC_ONLY(WriteBarrier);

  using HeapConsistency = cppgc::subtle::HeapConsistency;

 public:
  using GenerationalCallback =
      void (*)(const HeapConsistency::WriteBarrierParams&, void* element);

  // Returns false if no heap in the process is incrementally marking or uses
  // generations, in which case no write needs a barrier. May spuriously return
  // true; the barriers below are exact.
  ALWAYS_INLINE static bool MayBeNeeded() {
    return cppgc::internal::WriteBarrier::IsEnabled();
  }

  // Cannot refer to blink::Member and friends here due to cyclic includes.
  template <typename T,
            typename WeaknessTag,
            typename WriteBarrierPolicy,
            typename CheckingPolicy,
            typename StorageType>
  ALWAYS_INLINE static void DispatchForObject(
      cppgc::internal::BasicMember<T,
                                   WeaknessTag,
                                   WriteBarrierPolicy,
                                   CheckingPolicy,
                                   StorageType>* element) {
    // This is the barrier of a regular assignment to a Member. The storage is at
    // the start of the Member.
    cppgc::internal::DijkstraWriteBarrierPolicy::AssigningBarrier<
        StorageType::kWriteBarrierSlotType>(static_cast<const void*>(element),
                                            element->GetRawStorage());
  }

  ALWAYS_INLINE static void DispatchForUncompressedSlot(void* slot,
                                                        void* value) {
    if (MayBeNeeded()) [[unlikely]] {
      DispatchForUncompressedSlotSlow(slot, value);
    }
  }

  // Barrier for `length` elements that were constructed inside of a backing
  // store. `trace_callback` traces a single element. `generational_callback` is
  // called for the first element.
  ALWAYS_INLINE static void DispatchForElements(
      void* first_element,
      size_t element_size,
      size_t length,
      cppgc::TraceCallback trace_callback,
      GenerationalCallback generational_callback) {
    if (MayBeNeeded()) [[unlikely]] {
      DispatchForElementsSlow(first_element, element_size, length,
                              trace_callback, generational_callback);
    }
  }

  // Processes `object` again if it has already been marked.
  ALWAYS_INLINE static void RetraceIfMarked(const void* object) {
    if (MayBeNeeded()) [[unlikely]] {
      RetraceIfMarkedSlow(object);
    }
  }

 private:
  NOINLINE PRESERVE_MOST static void DispatchForUncompressedSlotSlow(
      void* slot,
      void* value);
  NOINLINE PRESERVE_MOST static void DispatchForElementsSlow(
      void* first_element,
      size_t element_size,
      size_t length,
      cppgc::TraceCallback trace_callback,
      GenerationalCallback generational_callback);
  NOINLINE PRESERVE_MOST static void RetraceIfMarkedSlow(const void* object);
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_WRITE_BARRIER_H_
