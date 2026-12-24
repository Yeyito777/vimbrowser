// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_HTML_FORMS_AUTOFILL_EVENT_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_HTML_FORMS_AUTOFILL_EVENT_H_

#include "third_party/blink/renderer/bindings/core/v8/idl_types.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_autofill_field_data.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_autofill_refill_callback.h"
#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/events/event.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"

namespace blink {

class AutofillFieldData;

// Nothing fills forms in this browser, so no event of this type is ever made.
// The class only backs the interface object pages can look for.
class CORE_EXPORT AutofillEvent : public Event {
  DEFINE_WRAPPERTYPEINFO();

 public:
  const AtomicString& InterfaceName() const override;

  // IDL-exposed methods/attributes
  V8AutofillRefillCallback* refill(ScriptState*);
  const HeapVector<Member<AutofillFieldData>>& autofillValues() const;

  void Trace(Visitor*) const final;

 private:
  HeapVector<Member<AutofillFieldData>> field_data_;
  Member<V8AutofillRefillCallback> refill_callback_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_HTML_FORMS_AUTOFILL_EVENT_H_
