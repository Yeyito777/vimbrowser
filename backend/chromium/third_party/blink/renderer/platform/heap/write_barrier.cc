// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/heap/write_barrier.h"

#include "third_party/blink/renderer/platform/heap/thread_state_storage.h"

namespace blink {

// static
void WriteBarrier::DispatchForUncompressedSlotSlow(void* slot, void* value) {
  HeapConsistency::WriteBarrierParams params;
  switch (HeapConsistency::GetWriteBarrierType(slot, value, params)) {
    case HeapConsistency::WriteBarrierType::kMarking:
      HeapConsistency::DijkstraWriteBarrier(params, value);
      break;
    case HeapConsistency::WriteBarrierType::kGenerational:
      HeapConsistency::GenerationalBarrierForUncompressedSlot(params, slot);
      break;
    case HeapConsistency::WriteBarrierType::kNone:
      break;
  }
}

// static
void WriteBarrier::DispatchForElementsSlow(
    void* first_element,
    size_t element_size,
    size_t length,
    cppgc::TraceCallback trace_callback,
    GenerationalCallback generational_callback) {
  HeapConsistency::WriteBarrierParams params;
  // `first_element` points into a backing store. The element is not necessarily
  // a garbage collected type but may be kept inline.
  switch (HeapConsistency::GetWriteBarrierType(
      first_element, params, []() -> cppgc::HeapHandle& {
        return ThreadStateStorage::Current()->heap_handle();
      })) {
    case HeapConsistency::WriteBarrierType::kMarking:
      HeapConsistency::DijkstraWriteBarrierRange(
          params, first_element, element_size, length, trace_callback);
      break;
    case HeapConsistency::WriteBarrierType::kGenerational:
      generational_callback(params, first_element);
      break;
    case HeapConsistency::WriteBarrierType::kNone:
      break;
  }
}

// static
void WriteBarrier::RetraceIfMarkedSlow(const void* object) {
  HeapConsistency::WriteBarrierParams params;
  if (HeapConsistency::GetWriteBarrierType(object, params) ==
      HeapConsistency::WriteBarrierType::kMarking) {
    HeapConsistency::SteeleWriteBarrier(params, object);
  }
}

}  // namespace blink
