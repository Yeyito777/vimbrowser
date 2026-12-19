/*
 *  Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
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

#include "third_party/blink/renderer/modules/plugins/dom_plugin.h"

#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"

namespace blink {

DOMPlugin::DOMPlugin(LocalDOMWindow* window, const String& name)
    : ExecutionContextClient(window), name_(name) {}

void DOMPlugin::Trace(Visitor* visitor) const {
  ScriptWrappable::Trace(visitor);
  ExecutionContextClient::Trace(visitor);
}

String DOMPlugin::name() const {
  return name_;
}

String DOMPlugin::filename() const {
  return "internal-pdf-viewer";
}

String DOMPlugin::description() const {
  return "Portable Document Format";
}

unsigned DOMPlugin::length() const {
  return DOMMimeType::kTypes.size();
}

DOMMimeType* DOMPlugin::item(unsigned index) {
  if (index >= length()) {
    return nullptr;
  }
  return MakeGarbageCollected<DOMMimeType>(this, DOMMimeType::kTypes[index]);
}

DOMMimeType* DOMPlugin::namedItem(const AtomicString& property_name) {
  for (unsigned i = 0; i < length(); ++i) {
    if (property_name == DOMMimeType::kTypes[i]) {
      return item(i);
    }
  }
  return nullptr;
}

void DOMPlugin::NamedPropertyEnumerator(Vector<String>& property_names,
                                        ExceptionState&) const {
  property_names.ReserveInitialCapacity(length());
  for (auto* type : DOMMimeType::kTypes) {
    property_names.UncheckedAppend(String(type));
  }
}

bool DOMPlugin::NamedPropertyQuery(const AtomicString& property_name,
                                   ExceptionState&) const {
  for (auto* type : DOMMimeType::kTypes) {
    if (property_name == type) {
      return true;
    }
  }
  return false;
}

}  // namespace blink
