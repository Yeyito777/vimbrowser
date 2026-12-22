/*
 *  Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
 *  Copyright (C) 2008 Apple Inc. All rights reserved.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 *  MA 02110-1301 USA
 */

#include "third_party/blink/renderer/modules/plugins/dom_plugin_array.h"

#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/page/pdf_viewer.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"

namespace blink {

DOMPluginArray::DOMPluginArray(LocalDOMWindow* window) : window_(window) {}

void DOMPluginArray::Trace(Visitor* visitor) const {
  visitor->Trace(window_);
  for (const auto& plugin : plugins_) {
    visitor->Trace(plugin);
  }
  ScriptWrappable::Trace(visitor);
}

unsigned DOMPluginArray::length() const {
  return window_ && IsPdfViewerEnabled(window_->GetFrame()) ? kNames.size() : 0;
}

DOMPlugin* DOMPluginArray::item(unsigned index) {
  if (index >= length()) {
    return nullptr;
  }
  // Keep the SameObject array and any issued aliases stable across live
  // policy changes. Merely asking for the length creates no plugin objects.
  if (!plugins_[index]) {
    plugins_[index] =
        MakeGarbageCollected<DOMPlugin>(window_.Get(), kNames[index]);
  }
  return plugins_[index].Get();
}

DOMPlugin* DOMPluginArray::namedItem(const AtomicString& property_name) {
  for (unsigned i = 0; i < kNames.size(); ++i) {
    if (property_name == kNames[i]) {
      return item(i);
    }
  }
  return nullptr;
}

void DOMPluginArray::NamedPropertyEnumerator(Vector<String>& property_names,
                                             ExceptionState&) const {
  const unsigned count = length();
  property_names.ReserveInitialCapacity(count);
  for (unsigned i = 0; i < count; ++i) {
    property_names.UncheckedAppend(String(kNames[i]));
  }
}

bool DOMPluginArray::NamedPropertyQuery(const AtomicString& property_name,
                                        ExceptionState&) const {
  for (auto* name : kNames) {
    if (property_name == name) {
      return length() != 0;
    }
  }
  return false;
}

void DOMPluginArray::refresh(bool reload) {
  if (!window_) {
    return;
  }
  if (reload && window_->GetFrame()) {
    window_->GetFrame()->Reload(WebFrameLoadType::kReload);
  }
}

}  // namespace blink
