// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/css/document_style_environment_variables.h"

#include "third_party/blink/renderer/core/css/font_size_functions.h"
#include "third_party/blink/renderer/core/css/style_engine.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/settings.h"
#include "third_party/blink/renderer/core/frame/web_feature.h"
#include "third_party/blink/renderer/platform/instrumentation/use_counter.h"
#include "third_party/blink/renderer/platform/wtf/text/string_hasher.h"

namespace blink {

CSSVariableData* DocumentStyleEnvironmentVariables::ResolveVariable(
    const AtomicString& name,
    Vector<unsigned> indices,
    bool record_metrics) {
  // Mark the variable as seen so we will invalidate the style if we change it.
  seen_variables_.insert(name);
  return StyleEnvironmentVariables::ResolveVariable(name, std::move(indices));
}

CSSVariableData* DocumentStyleEnvironmentVariables::ResolveVariable(
    const AtomicString& name,
    Vector<unsigned> indices) {
  return ResolveVariable(name, std::move(indices), true /* record_metrics */);
}

void DocumentStyleEnvironmentVariables::InvalidateVariable(
    const AtomicString& name) {
  DCHECK(document_);

  // Invalidate the document if we have seen this variable on this document.
  if (seen_variables_.Contains(name)) {
    document_->GetStyleEngine().EnvironmentVariableChanged();
  }

  StyleEnvironmentVariables::InvalidateVariable(name);
}

DocumentStyleEnvironmentVariables::DocumentStyleEnvironmentVariables(
    StyleEnvironmentVariables& parent,
    Document& document)
    : StyleEnvironmentVariables(parent), document_(&document) {
  UpdatePreferredTextScaleFromDocument();
}

void DocumentStyleEnvironmentVariables::UpdatePreferredTextScaleFromDocument() {
  double scale_factor;

  Settings* settings = document_->GetSettings();
  if (!settings) {
    // Non-rendered documents (no Frame) return nullptr for GetSettings().
    return;
  }

  if (document_->TextScaleMetaTagPresent()) {
    // But if a page includes meta, they are signaling to us that the page will
    // handle scaling themselves, so we populate env() to let them use it.
    scale_factor = FontSizeFunctions::SnapToClosestFontScaleBucket(
                       settings->GetAccessibilityFontScaleFactor()) *
                   (settings->GetDefaultFontSize() / 16.0);
  } else {
    scale_factor = FontSizeFunctions::SnapToClosestFontScaleBucket(
        settings->GetAccessibilityFontScaleFactor());
  }

  SetVariable(UADefinedVariable::kPreferredTextScale,
              String::Number(scale_factor));
}

}  // namespace blink
