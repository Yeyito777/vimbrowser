// Copyright 2015 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "src/utils/address-map.h"

#include "src/execution/isolate.h"
#include "src/roots/roots-inl.h"

namespace v8 {
namespace internal {

RootIndexTable::RootIndexTable(const RootsTable& roots) : roots_(roots) {
  slots_.fill(RootIndex::kRootListLength);
  for (RootIndex index = RootIndex::kFirstImmortalImmovableRoot;
       index <= RootIndex::kLastImmortalImmovableRoot; ++index) {
    Address key = roots_[index];
    if (!IsHeapObject(Tagged<Object>(key))) continue;
    // Some entries initially alias an earlier root. As in serialization,
    // only the first index for each object is canonical.
    RootIndex& entry = slots_[FindSlot(key)];
    if (entry == RootIndex::kRootListLength) entry = index;
  }
}

RootIndexMap::RootIndexMap(Isolate* isolate) : map_(isolate->root_index_map()) {
  if (map_ == nullptr) {
    auto* table = new RootIndexTable(isolate->roots_table());
    isolate->set_root_index_map(table);
    map_ = table;
  }
}

}  // namespace internal
}  // namespace v8
