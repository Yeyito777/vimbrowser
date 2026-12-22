// Copyright 2015 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef V8_UTILS_ADDRESS_MAP_H_
#define V8_UTILS_ADDRESS_MAP_H_

#include <array>

#include "src/base/bits.h"
#include "src/base/hashmap.h"
#include "src/common/assert-scope.h"
#include "src/objects/heap-object.h"
#include "src/roots/roots.h"

namespace v8 {
namespace internal {

class AddressToIndexHashMap
    : public base::TemplateHashMapImpl<uintptr_t, uint32_t,
                                       base::KeyEqualityMatcher<intptr_t>,
                                       base::DefaultAllocationPolicy> {
 public:
  using Entry = base::TemplateHashMapEntry<uintptr_t, uint32_t>;

  inline void Set(Address key, uint32_t index) {
    LookupOrInsert(key, Hash(key))->value = index;
  }

  inline Maybe<uint32_t> Get(Address key) const {
    Entry* entry = Lookup(key, Hash(key));
    if (entry == nullptr) return Nothing<uint32_t>();
    return Just(entry->value);
  }

 private:
  static uint32_t Hash(uintptr_t key) { return static_cast<uint32_t>(key); }
};

// A reverse index over the isolate's existing immovable root slots. The keys
// already live at stable addresses in RootsTable, so store just their indices.
// Construction is single-threaded. Brokers and serializers only read it.
class RootIndexTable {
 public:
  explicit RootIndexTable(const RootsTable& roots);

  RootIndex Lookup(Address key) const { return slots_[FindSlot(key)]; }

 private:
  static constexpr uint32_t kCount =
      static_cast<uint32_t>(RootIndex::kImmortalImmovableRootsCount);
  // At most 2/3 full, with at least one empty slot to terminate every probe.
  static constexpr uint32_t kCapacity =
      base::bits::RoundUpToPowerOfTwo32(kCount + (kCount + 1) / 2);
  static_assert(kCapacity > kCount);

  uint32_t FindSlot(Address key) const {
    // Heap addresses are aligned. Use the high bits of a multiplicative
    // hash, but always compare full addresses, including the cage base.
    constexpr int kShift = 32 - base::bits::CountTrailingZeros32(kCapacity);
    uint32_t slot = (static_cast<uint32_t>(key) * 0x9e3779b9u) >> kShift;
    while (slots_[slot] != RootIndex::kRootListLength &&
           roots_[slots_[slot]] != key) {
      slot = (slot + 1) & (kCapacity - 1);
    }
    return slot;
  }

  const RootsTable& roots_;
  std::array<RootIndex, kCapacity> slots_;
};

class RootIndexMap {
 public:
  explicit RootIndexMap(Isolate* isolate);
  RootIndexMap(const RootIndexMap&) = delete;
  RootIndexMap& operator=(const RootIndexMap&) = delete;

  // Returns true on successful lookup and sets *|out_root_list|.
  V8_EXPORT_PRIVATE bool Lookup(Tagged<HeapObject> obj,
                                RootIndex* out_root_list) const {
    RootIndex index = map_->Lookup(obj.ptr());
    if (index == RootIndex::kRootListLength) return false;
    *out_root_list = index;
    return true;
  }

 private:
  const RootIndexTable* map_;
};

}  // namespace internal
}  // namespace v8

#endif  // V8_UTILS_ADDRESS_MAP_H_
