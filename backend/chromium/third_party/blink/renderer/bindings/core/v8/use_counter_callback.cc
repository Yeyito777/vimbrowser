// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/bindings/core/v8/use_counter_callback.h"

#include "third_party/blink/public/common/scheme_registry.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/deprecation/deprecation.h"
#include "third_party/blink/renderer/core/frame/web_feature.h"
#include "third_party/blink/renderer/platform/bindings/v8_per_isolate_data.h"
#include "third_party/blink/renderer/platform/weborigin/scheme_registry.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"

namespace blink {

void UseCounterCallback(v8::Isolate* isolate,
                        v8::Isolate::UseCounterFeature feature) {
  if (feature != v8::Isolate::kBreakIterator &&
      feature != v8::Isolate::kSharedArrayBufferConstructed) {
    // Nothing is reported about the other features.
    return;
  }
  if (V8PerIsolateData::From(isolate)->IsUseCounterDisabled()) {
    return;
  }

  ExecutionContext* execution_context = CurrentExecutionContext(isolate);
  if (feature == v8::Isolate::kBreakIterator) {
    Deprecation::CountDeprecation(execution_context,
                                  WebFeature::kBreakIterator);
    return;
  }
  // This callback can be called in a setup where it is not possible to retrieve
  // the current ExecutionContext, e.g. when a shared WebAssembly memory grew on
  // a concurrent worker, and the interrupt that should take care of growing the
  // WebAssembly memory on the current memory was triggered within the execution
  // of a regular expression.
  if (!execution_context) {
    return;
  }

  bool is_cross_origin_isolated =
      execution_context->CrossOriginIsolatedCapability();
  String protocol = execution_context->GetSecurityOrigin()->Protocol();
  bool scheme_allows_sab =
      SchemeRegistry::ShouldTreatURLSchemeAsAllowingSharedArrayBuffers(
          protocol);

  if (!is_cross_origin_isolated &&
      CommonSchemeRegistry::IsExtensionScheme(protocol.Ascii())) {
    DCHECK(scheme_allows_sab);
    Deprecation::CountDeprecation(
        execution_context,
        WebFeature::kV8SharedArrayBufferConstructedInExtensionWithoutIsolation);
  } else if (!is_cross_origin_isolated && !scheme_allows_sab) {
    // File an issue. It is performance critical to only file the issue once per
    // context.
    if (!execution_context->has_filed_shared_array_buffer_creation_issue()) {
      execution_context->FileSharedArrayBufferCreationIssue();
    }
    Deprecation::CountDeprecation(
        execution_context,
        WebFeature::kV8SharedArrayBufferConstructedWithoutIsolation);
  }
}

}  // namespace blink
