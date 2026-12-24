// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_VIEWS_VIEW_UTILS_H_
#define UI_VIEWS_VIEW_UTILS_H_

#include <memory>
#include <string>

#include "base/debug/stack_trace.h"
#include "ui/base/class_property.h"
#include "ui/base/metadata/metadata_types.h"
#include "ui/base/metadata/metadata_utils.h"
#include "ui/views/views_export.h"

namespace views {

class View;

VIEWS_EXPORT extern const ui::ClassProperty<base::debug::StackTrace*>* const
    kViewStackTraceKey;

template <typename V>
bool IsViewClass(const View* view) {
  return ui::metadata::IsClass<V, View>(view);
}

template <typename V>
V* AsViewClass(View* view) {
  return IsViewClass<V>(view) ? static_cast<V*>(view) : nullptr;
}

template <typename V>
const V* AsViewClass(const View* view) {
  return IsViewClass<V>(view) ? static_cast<const V*>(view) : nullptr;
}

template <typename V>
std::unique_ptr<V> AsViewClass(std::unique_ptr<View>&& view) {
  if (IsViewClass<V>(view.get())) {
    auto* result = static_cast<V*>(view.release());
    return std::unique_ptr<V>(result);
  }
  return nullptr;
}

VIEWS_EXPORT std::string GetViewDebugInfo(View* view);

}  // namespace views

#endif  // UI_VIEWS_VIEW_UTILS_H_
