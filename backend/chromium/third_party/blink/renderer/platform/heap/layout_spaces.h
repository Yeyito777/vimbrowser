// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_LAYOUT_SPACES_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_LAYOUT_SPACES_H_

#include "third_party/blink/renderer/platform/platform_export.h"
#include "v8/include/cppgc/custom-space.h"

// Loading a page makes tens of thousands of small objects that die soon. In the
// shared spaces they leave holes between objects that stay, and Oilpan only
// returns memory in whole pages, so the holes last as long as the page. A class
// chooses one of the spaces below with
//
//   using AllocationSpace = TemporarySpace;
//
// Raw pointers to these objects are held on the stack: the spaces must not move
// them.

namespace blink {

// Objects that never outlive a layout or the parser.
class PLATFORM_EXPORT TemporarySpace final
    : public cppgc::CustomSpace<TemporarySpace> {
 public:
  static constexpr cppgc::CustomSpaceIndex kSpaceIndex = 5;
};

// Results of layout. Most are replaced by the next layout of the same box.
class PLATFORM_EXPORT LayoutResultSpace final
    : public cppgc::CustomSpace<LayoutResultSpace> {
 public:
  static constexpr cppgc::CustomSpaceIndex kSpaceIndex = 6;
};

}  // namespace blink

namespace cppgc {

template <typename T>
  requires requires { typename T::AllocationSpace; }
struct SpaceTrait<T> {
  using Space = typename T::AllocationSpace;
};

}  // namespace cppgc

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_HEAP_LAYOUT_SPACES_H_
