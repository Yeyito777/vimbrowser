/*
 * Copyright (C) 2013 Google Inc. All rights reserved.
 * Copyright (C) 2014 Apple Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *     * Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following disclaimer
 * in the documentation and/or other materials provided with the
 * distribution.
 *     * Neither the name of Google Inc. nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_DOM_ELEMENT_DATA_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_DOM_ELEMENT_DATA_H_

#include "base/containers/span.h"
#include "base/types/pass_key.h"
#include "third_party/blink/renderer/core/dom/attribute.h"
#include "third_party/blink/renderer/core/dom/attribute_collection.h"
#include "third_party/blink/renderer/core/dom/space_split_string.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/wtf/bit_field.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"

namespace blink {

class CSSPropertyValueSet;

// Attributes follow the header in the same Oilpan allocation. Parsed and
// cloned elements can share an immutable array. Writes detach it first, so
// both forms have the same layout, lookup, tracing and destruction.
class ElementData final : public GarbageCollected<ElementData> {
 private:
  using PassKey = base::PassKey<ElementData>;
  enum class CopyMode { kMakeShareable, kMakeUnique, kGrow };

 public:
  ElementData();
  ElementData(PassKey, base::span<const Attribute>);
  ElementData(PassKey, const ElementData&, CopyMode);
  ElementData(const ElementData&) = delete;
  ElementData& operator=(const ElementData&) = delete;
  ~ElementData();

  static ElementData* CreateWithAttributes(base::span<const Attribute>);

  void ClearClass() const { class_names_.Clear(); }
  void SetClass(const AtomicString& class_names) const {
    DCHECK(!class_names.empty());
    class_names_.Set(class_names);
  }
  void SetClassFoldingCase(const AtomicString& class_names) const {
    if (class_names.ContainsNoAsciiUpper()) {
      return SetClass(class_names);
    }
    return SetClass(class_names.LowerASCII());
  }
  const SpaceSplitString& ClassNames() const { return class_names_; }

  const AtomicString& IdForStyleResolution() const {
    return id_for_style_resolution_;
  }
  AtomicString SetIdForStyleResolution(AtomicString new_id) const {
    return std::exchange(id_for_style_resolution_, std::move(new_id));
  }

  const CSSPropertyValueSet* InlineStyle() const { return inline_style_.Get(); }

  const CSSPropertyValueSet* PresentationAttributeStyle() const {
    return presentation_attribute_style_.Get();
  }

  base::span<const Attribute> AttributesSpan() const {
    // SAFETY: The factories and Append allocate space for the array before
    // publishing its length. Only the initialized prefix is exposed.
    return UNSAFE_BUFFERS(
        base::span(attribute_array_, bit_field_.get<ArraySize>()));
  }
  AttributeCollection Attributes() const {
    return AttributeCollection(AttributesSpan());
  }

  bool HasID() const { return !id_for_style_resolution_.IsNull(); }
  bool HasClass() const { return !class_names_.IsNull(); }

  bool IsEquivalent(const ElementData* other) const;

  bool IsUnique() const { return bit_field_.get<IsUniqueFlag>(); }

  void Trace(Visitor*) const;

 private:
  // Tracing visits only the fixed header. Attribute names and values use
  // ref-counted strings, and the length is read only on the main thread.
  using BitField = SingleThreadedBitField<uint32_t>;
  using IsUniqueFlag =
      BitField::DefineFirstValue<bool, 1, BitFieldValueConstness::kConst>;
  static constexpr unsigned kSizeBits = 28;
  static constexpr unsigned kMaxSize = (1u << kSizeBits) - 1;
  using ArraySize = IsUniqueFlag::DefineNextValue<uint32_t, kSizeBits>;
  using PresentationAttributeStyleIsDirty = ArraySize::DefineNextValue<bool, 1>;
  using StyleAttributeIsDirty =
      PresentationAttributeStyleIsDirty::DefineNextValue<bool, 1>;
  using SvgAttributesAreDirty = StyleAttributeIsDirty::DefineNextValue<bool, 1>;

  ElementData* MakeUniqueCopy() const;
  ElementData* MakeShareableCopy() const;
  [[nodiscard]] static ElementData* Append(ElementData*,
                                           const QualifiedName&,
                                           const AtomicString&);
  void Remove(unsigned index);
  Attribute& MutableAttributeAt(unsigned index) {
    DCHECK(IsUnique());
    return MutableAttributes()[index];
  }
  base::span<Attribute> MutableAttributes() {
    // SAFETY: Same bounds as AttributesSpan().
    return UNSAFE_BUFFERS(
        base::span(attribute_array_, bit_field_.get<ArraySize>()));
  }

  bool presentation_attribute_style_is_dirty() const {
    return bit_field_.get<PresentationAttributeStyleIsDirty>();
  }
  bool style_attribute_is_dirty() const {
    return bit_field_.get<StyleAttributeIsDirty>();
  }
  bool svg_attributes_are_dirty() const {
    return bit_field_.get<SvgAttributesAreDirty>();
  }

  // Following 3 fields are meant to be mutable and can change even when const.
  void SetPresentationAttributeStyleIsDirty(
      bool presentation_attribute_style_is_dirty) const {
    bit_field_.set<PresentationAttributeStyleIsDirty>(
        presentation_attribute_style_is_dirty);
  }
  void SetStyleAttributeIsDirty(bool style_attribute_is_dirty) const {
    bit_field_.set<StyleAttributeIsDirty>(style_attribute_is_dirty);
  }
  void SetSvgAttributesAreDirty(bool svg_attributes_are_dirty) const {
    bit_field_.set<SvgAttributesAreDirty>(svg_attributes_are_dirty);
  }

  mutable BitField bit_field_;

  mutable Member<CSSPropertyValueSet> inline_style_;
  mutable Member<CSSPropertyValueSet> presentation_attribute_style_;
  mutable SpaceSplitString class_names_;
  mutable AtomicString id_for_style_resolution_;

  Attribute attribute_array_[0];

  friend class Element;
  friend class HTMLImageElement;
  friend class SVGElement;
};

template <>
struct ThreadingTrait<ElementData> {
  static constexpr ThreadAffinity kAffinity = kMainThreadOnly;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_DOM_ELEMENT_DATA_H_
