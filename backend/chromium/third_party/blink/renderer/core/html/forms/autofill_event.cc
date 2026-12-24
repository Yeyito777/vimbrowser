// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/html/forms/autofill_event.h"

#include "third_party/blink/renderer/core/event_interface_names.h"

namespace blink {

void AutofillEvent::Trace(Visitor* visitor) const {
  visitor->Trace(field_data_);
  visitor->Trace(refill_callback_);
  Event::Trace(visitor);
}

const AtomicString& AutofillEvent::InterfaceName() const {
  return event_interface_names::kAutofillEvent;
}

const HeapVector<Member<AutofillFieldData>>& AutofillEvent::autofillValues()
    const {
  return field_data_;
}

V8AutofillRefillCallback* AutofillEvent::refill(ScriptState*) {
  return refill_callback_.Get();
}

}  // namespace blink
