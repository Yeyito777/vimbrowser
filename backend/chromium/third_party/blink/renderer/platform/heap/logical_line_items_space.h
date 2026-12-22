// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_LOGICAL_LINE_ITEMS_SPACE_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_LOGICAL_LINE_ITEMS_SPACE_H_

#include "third_party/blink/renderer/platform/platform_export.h"
#include "v8/include/cppgc/custom-space.h"

namespace blink {

// LogicalLineItems are temporary buffers during layout. Interleaving them
// with retained physical fragments pins the space between fragments even
// after GC. Keep these buffers together so their pages can be released in
// full. Layout holds raw pointers to the buffers, so this space must not move.
class PLATFORM_EXPORT LogicalLineItemsSpace final
    : public cppgc::CustomSpace<LogicalLineItemsSpace> {
 public:
  static constexpr cppgc::CustomSpaceIndex kSpaceIndex = 5;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_LOGICAL_LINE_ITEMS_SPACE_H_
