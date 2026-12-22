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

#include "third_party/blink/renderer/modules/plugins/dom_mime_type_array.h"

#include "third_party/blink/renderer/modules/plugins/dom_plugin_array.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"

namespace blink {

DOMMimeTypeArray::DOMMimeTypeArray(DOMPluginArray* plugins) : plugins_(plugins) {}

void DOMMimeTypeArray::Trace(Visitor* visitor) const {
  visitor->Trace(plugins_);
  for (const auto& type : types_) {
    visitor->Trace(type);
  }
  ScriptWrappable::Trace(visitor);
}

unsigned DOMMimeTypeArray::length() const {
  return plugins_->length() ? types_.size() : 0;
}

DOMMimeType* DOMMimeTypeArray::item(unsigned index) {
  if (index >= types_.size()) {
    return nullptr;
  }
  auto* plugin = plugins_->item(0);
  if (!plugin) {
    return nullptr;
  }
  if (!types_[index]) {
    types_[index] = plugin->item(index);
  }
  return types_[index].Get();
}

DOMMimeType* DOMMimeTypeArray::namedItem(const AtomicString& property_name) {
  for (unsigned i = 0; i < types_.size(); ++i) {
    if (property_name == DOMMimeType::kTypes[i]) {
      return item(i);
    }
  }
  return nullptr;
}

void DOMMimeTypeArray::NamedPropertyEnumerator(Vector<String>& property_names,
                                               ExceptionState& exception) const {
  if (auto* plugin = plugins_->item(0)) {
    plugin->NamedPropertyEnumerator(property_names, exception);
  }
}

bool DOMMimeTypeArray::NamedPropertyQuery(const AtomicString& property_name,
                                          ExceptionState& exception) const {
  auto* plugin = plugins_->item(0);
  return plugin && plugin->NamedPropertyQuery(property_name, exception);
}

}  // namespace blink
