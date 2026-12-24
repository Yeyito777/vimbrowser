// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_CSS_CSS_COUNTER_VALUE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_CSS_CSS_COUNTER_VALUE_H_

#include "third_party/blink/renderer/core/css/css_custom_ident_value.h"

namespace blink {

class CSSPrimitiveValue;

namespace cssvalue {

// Represents a parsed single counter value for 'counter-increment',
// 'counter-set', or 'counter-reset' properties.
//
// This class captures a single counter definition, which related to the
// grammar:
//   [ <counter-name> <integer>? ]+ | none
//
// Or specifically for 'counter-reset':
//   [ <counter-name> <integer>? | <reversed-counter-name> <integer>? ]+ | none
//
// It holds the counter identifier, an optional integer value, and a flag
// indicating if the `reversed()` function syntax was used. This value is
// produced by the parser and consumed to populate |CounterDirectives|.
class CSSCounterValue final : public CSSValue {
 public:
  CSSCounterValue(const CSSCustomIdentValue& identifier,
                  const CSSPrimitiveValue* value)
      : CSSValue(kCounterClass), identifier_(identifier), value_(value) {}

  const CSSCustomIdentValue* Identifier() const { return identifier_; }

  // Returns the integer or number value associated with the counter.
  // The number type is only used by
  // |HTMLOListElement::CollectStyleForPresentationAttribute| to avoid overflow.
  const CSSPrimitiveValue* Value() const { return value_; }

  bool Equals(const CSSCounterValue& other) const {
    return Identifier() == other.Identifier() && Value() == other.Value();
  }

  void TraceAfterDispatch(blink::Visitor* v) const {
    v->Trace(identifier_);
    v->Trace(value_);
    CSSValue::TraceAfterDispatch(v);
  }

  String CustomCSSText() const;

 private:
  Member<const CSSCustomIdentValue> identifier_;
  Member<const CSSPrimitiveValue> value_;
};

}  // namespace cssvalue

template <>
struct DowncastTraits<cssvalue::CSSCounterValue> {
  static bool AllowFrom(const CSSValue& value) {
    return value.IsCounterValue();
  }
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_CSS_CSS_COUNTER_VALUE_H_
