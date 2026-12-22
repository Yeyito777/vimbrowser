// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/modules/plugins/navigator_plugins.h"

#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/navigator.h"
#include "third_party/blink/renderer/core/page/pdf_viewer.h"
#include "third_party/blink/renderer/modules/plugins/dom_mime_type_array.h"
#include "third_party/blink/renderer/modules/plugins/dom_plugin_array.h"

namespace blink {

NavigatorPlugins::NavigatorPlugins(Navigator& navigator)
    : Supplement<Navigator>(navigator) {}

// static
NavigatorPlugins& NavigatorPlugins::From(Navigator& navigator) {
  auto* supplement = Supplement<Navigator>::From<NavigatorPlugins>(navigator);
  if (!supplement) {
    supplement = MakeGarbageCollected<NavigatorPlugins>(navigator);
    ProvideTo(navigator, supplement);
  }
  return *supplement;
}

// static
const char NavigatorPlugins::kSupplementName[] = "NavigatorPlugins";

// static
DOMPluginArray* NavigatorPlugins::plugins(Navigator& navigator) {
  auto& supplement = From(navigator);
  if (!supplement.plugins_) {
    supplement.plugins_ =
        MakeGarbageCollected<DOMPluginArray>(navigator.DomWindow());
  }
  return supplement.plugins_.Get();
}

// static
DOMMimeTypeArray* NavigatorPlugins::mimeTypes(Navigator& navigator) {
  auto& supplement = From(navigator);
  if (!supplement.mime_types_) {
    supplement.mime_types_ =
        MakeGarbageCollected<DOMMimeTypeArray>(plugins(navigator));
  }
  return supplement.mime_types_.Get();
}

// static
bool NavigatorPlugins::pdfViewerEnabled(Navigator& navigator) {
  auto* window = navigator.DomWindow();
  return window && IsPdfViewerEnabled(window->GetFrame());
}

// static
bool NavigatorPlugins::javaEnabled(Navigator& navigator) {
  return false;
}

void NavigatorPlugins::Trace(Visitor* visitor) const {
  visitor->Trace(plugins_);
  visitor->Trace(mime_types_);
  Supplement<Navigator>::Trace(visitor);
}

}  // namespace blink
