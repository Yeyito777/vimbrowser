// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/modules/csspaint/document_paint_definition.h"

#include <algorithm>
#include <utility>

namespace blink {

DocumentPaintDefinition::DocumentPaintDefinition(
    Vector<CSSPropertyID> native_invalidation_properties,
    Vector<AtomicString> custom_invalidation_properties,
    bool alpha)
    : native_invalidation_properties_(
          std::move(native_invalidation_properties)),
      custom_invalidation_properties_(
          std::move(custom_invalidation_properties)),
      alpha_(alpha),
      registered_definitions_count_(1u) {}

DocumentPaintDefinition::~DocumentPaintDefinition() = default;

bool DocumentPaintDefinition::RegisterAdditionalPaintDefinition(
    const CSSPaintDefinition& other) {
  if (other.NativeInvalidationProperties() != NativeInvalidationProperties() ||
      other.CustomInvalidationProperties() != CustomInvalidationProperties() ||
      other.GetPaintRenderingContext2DSettings()->alpha() != alpha()) {
    return false;
  }
  registered_definitions_count_++;
  return true;
}

bool DocumentPaintDefinition::RegisterAdditionalPaintDefinition(
    const Vector<CSSPropertyID>& native_properties,
    const Vector<AtomicString>& custom_properties,
    bool alpha) {
  if (native_properties != NativeInvalidationProperties() ||
      !std::ranges::equal(custom_properties, CustomInvalidationProperties()) ||
      alpha != this->alpha()) {
    return false;
  }
  registered_definitions_count_++;
  return true;
}

}  // namespace blink
