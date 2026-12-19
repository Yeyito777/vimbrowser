/*
 * Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "third_party/blink/renderer/core/dom/element_data.h"

#include <algorithm>
#include <memory>

#include "third_party/blink/renderer/core/css/css_property_value_set.h"
#include "third_party/blink/renderer/core/dom/qualified_name.h"
#include "third_party/blink/renderer/platform/wtf/size_assertions.h"
#include "v8/include/cppgc/explicit-management.h"
#include "v8/include/cppgc/object-size-trait.h"

namespace blink {

struct SameSizeAsElementData final
    : public GarbageCollected<SameSizeAsElementData> {
  unsigned bitfield;
  Member<void*> inline_style_;
  Member<void*> presentation_attribute_style_;
  SpaceSplitString class_names_;
  void* pointers[1];
};

ASSERT_SIZE(ElementData, SameSizeAsElementData);

static AdditionalBytes AttributeBytes(size_t capacity) {
  return AdditionalBytes(sizeof(Attribute) * capacity);
}

ElementData::ElementData() : bit_field_(IsUniqueFlag::encode(true)) {}

ElementData::ElementData(PassKey, base::span<const Attribute> attributes)
    : bit_field_(ArraySize::encode(attributes.size())) {
  std::uninitialized_copy(attributes.begin(), attributes.end(),
                          MutableAttributes().begin());
}

ElementData::ElementData(PassKey, const ElementData& other, CopyMode mode)
    : bit_field_(IsUniqueFlag::update(other.bit_field_.bits(),
                                      mode != CopyMode::kMakeShareable)),
      inline_style_(other.inline_style_),
      presentation_attribute_style_(other.presentation_attribute_style_),
      class_names_(other.class_names_),
      id_for_style_resolution_(other.id_for_style_resolution_) {
  // Growing transfers the same styles to the replacement header. Cloning
  // must isolate mutable styles, while detaching a shared array can keep its
  // immutable style until the first CSSOM write.
  if (mode == CopyMode::kMakeShareable) {
    if (inline_style_) {
      inline_style_ = inline_style_->ImmutableCopyIfNeeded();
    }
    if (presentation_attribute_style_) {
      presentation_attribute_style_ =
          presentation_attribute_style_->ImmutableCopyIfNeeded();
    }
  } else if (mode == CopyMode::kMakeUnique && other.IsUnique()) {
    if (inline_style_) {
      inline_style_ = inline_style_->MutableCopy();
    }
    if (presentation_attribute_style_) {
      presentation_attribute_style_ =
          presentation_attribute_style_->MutableCopy();
    }
  } else if (!other.IsUnique()) {
    DCHECK(!inline_style_ || !inline_style_->IsMutable());
    DCHECK(!presentation_attribute_style_ ||
           !presentation_attribute_style_->IsMutable());
  }
  auto attributes = other.AttributesSpan();
  std::uninitialized_copy(attributes.begin(), attributes.end(),
                          MutableAttributes().begin());
}

ElementData::~ElementData() {
  auto attributes = MutableAttributes();
  std::destroy(attributes.begin(), attributes.end());
}

ElementData* ElementData::CreateWithAttributes(
    base::span<const Attribute> attributes) {
  CHECK_LE(attributes.size(), kMaxSize);
  return MakeGarbageCollected<ElementData>(AttributeBytes(attributes.size()),
                                           PassKey(), attributes);
}

ElementData* ElementData::MakeUniqueCopy() const {
  return MakeGarbageCollected<ElementData>(
      AttributeBytes(AttributesSpan().size()), PassKey(), *this,
      CopyMode::kMakeUnique);
}

ElementData* ElementData::MakeShareableCopy() const {
  DCHECK(IsUnique());
  return MakeGarbageCollected<ElementData>(
      AttributeBytes(AttributesSpan().size()), PassKey(), *this,
      CopyMode::kMakeShareable);
}

ElementData* ElementData::Append(ElementData* data,
                                 const QualifiedName& name,
                                 const AtomicString& value) {
  const unsigned size = data ? data->bit_field_.get<ArraySize>() : 0;
  CHECK_LT(size, kMaxSize);
  if (!data) {
    data = MakeGarbageCollected<ElementData>(AttributeBytes(1));
  } else if (!data->IsUnique()) {
    // Detach and reserve the new slot in one allocation.
    data = MakeGarbageCollected<ElementData>(
        AttributeBytes(size + 1), PassKey(), *data, CopyMode::kMakeUnique);
  } else {
    // The Oilpan object already records the capacity. Most small arrays are
    // populated consecutively, while they can still grow in place.
    const size_t bytes =
        cppgc::subtle::ObjectSizeTrait<ElementData>::GetSize(*data);
    if (bytes < sizeof(ElementData) + AttributeBytes(size + 1).value) {
      // Reserve 1, 2, 4, 6, 9, ... slots, retaining spare space after removals.
      const unsigned capacity = size <= 2
                                    ? std::max(1u, size * 2)
                                    : std::min(kMaxSize, size + (size + 1) / 2);
      const AdditionalBytes extra = AttributeBytes(capacity);
      if (size >= 32 || !cppgc::subtle::Resize(*data, extra)) {
        data = MakeGarbageCollected<ElementData>(extra, PassKey(), *data,
                                                 CopyMode::kGrow);
      }
    }
  }
  // SAFETY: All paths above reserve at least size + 1 attributes.
  UNSAFE_BUFFERS(new (&data->attribute_array_[size]) Attribute(name, value));
  data->bit_field_.set<ArraySize>(size + 1);
  return data;
}

void ElementData::Remove(unsigned index) {
  DCHECK(IsUnique());
  auto attributes = MutableAttributes();
  CHECK_LT(index, attributes.size());
  auto suffix = attributes.subspan(index);
  std::move(suffix.begin() + 1, suffix.end(), suffix.begin());
  std::destroy_at(&attributes.back());
  bit_field_.set<ArraySize>(attributes.size() - 1);
}

bool ElementData::IsEquivalent(const ElementData* other) const {
  AttributeCollection attributes = Attributes();
  if (!other)
    return attributes.IsEmpty();

  AttributeCollection other_attributes = other->Attributes();
  if (attributes.size() != other_attributes.size())
    return false;

  for (const Attribute& attribute : attributes) {
    const Attribute* other_attr = other_attributes.Find(attribute.GetName());
    if (!other_attr || attribute.Value() != other_attr->Value())
      return false;
  }
  return true;
}

void ElementData::Trace(Visitor* visitor) const {
  visitor->Trace(inline_style_);
  visitor->Trace(presentation_attribute_style_);
  visitor->Trace(class_names_);
}

}  // namespace blink
