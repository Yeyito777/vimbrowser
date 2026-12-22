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

#include "third_party/blink/renderer/modules/plugins/dom_mime_type.h"

#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/page/pdf_viewer.h"
#include "third_party/blink/renderer/modules/plugins/dom_plugin.h"

namespace blink {

DOMMimeType::DOMMimeType(DOMPlugin* plugin, const String& type)
    : plugin_(plugin), type_(type) {}

void DOMMimeType::Trace(Visitor* visitor) const {
  visitor->Trace(plugin_);
  ScriptWrappable::Trace(visitor);
}

const String& DOMMimeType::type() const {
  return type_;
}

String DOMMimeType::suffixes() const {
  return "pdf";
}

String DOMMimeType::description() const {
  return plugin_->description();
}

DOMPlugin* DOMMimeType::enabledPlugin() const {
  auto* window = plugin_->DomWindow();
  return window && IsPdfViewerEnabled(window->GetFrame()) ? plugin_.Get()
                                                         : nullptr;
}

}  // namespace blink
