// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_BASE_METADATA_METADATA_TYPES_H_
#define UI_BASE_METADATA_METADATA_TYPES_H_

#include <stdint.h>

#include <concepts>
#include <map>
#include <memory>
#include <string_view>
#include <type_traits>

#include "base/callback_list.h"
#include "base/component_export.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr_exclusion.h"

namespace ui {
namespace metadata {

// The type to pass a property value of type T to its setter.
template <typename T>
using ArgType =
    std::conditional_t<std::is_fundamental_v<T> || std::is_enum_v<T> ||
                           std::is_pointer_v<T> ||
                           (std::movable<T> && !std::copyable<T>),
                       T,
                       const T&>;

// Used to identify the CallbackList<> within the PropertyChangedVectors map.
using PropertyKey = const void*;

// Used to generate property keys when a single field needs multiple property
// keys - for example, if you have a single "bounds" field which is a gfx::Rect
// and want to have four separate properties that all use that field, you can
// use MakeUniquePropertyKey() rather than using &bounds_ + 0, &bounds_ + 1,
// and so on. This avoids unsafe buffer use warnings.
static inline PropertyKey MakeUniquePropertyKey(PropertyKey base,
                                                uintptr_t offset) {
  return reinterpret_cast<PropertyKey>(reinterpret_cast<uintptr_t>(base) +
                                       offset);
}

using PropertyChangedCallbacks = base::RepeatingClosureList;
using PropertyChangedCallback = PropertyChangedCallbacks::CallbackType;

// Names a class and its parent class, for class names and checked casts (see
// metadata_utils.h). Each class with metadata has one static const instance.
class ClassMetaData {
 public:
  constexpr ClassMetaData(std::string_view type_name,
                          const ClassMetaData* parent_class_meta_data)
      : type_name_(type_name),
        parent_class_meta_data_(parent_class_meta_data) {}
  ClassMetaData(const ClassMetaData&) = delete;
  ClassMetaData& operator=(const ClassMetaData&) = delete;

  std::string_view type_name() const { return type_name_; }
  const ClassMetaData* parent_class_meta_data() const {
    return parent_class_meta_data_;
  }

 private:
  const std::string_view type_name_;
  // Points to static data.
  RAW_PTR_EXCLUSION const ClassMetaData* const parent_class_meta_data_;
};

// Interface for classes that provide ClassMetaData (via macros in
// metadata_header_macros.h). GetClassMetaData() is automatically overridden and
// implemented in the relevant macros, so a class must merely have
// MetaDataProvider somewhere in its ancestry.
class COMPONENT_EXPORT(UI_BASE_METADATA) MetaDataProvider {
 public:
  MetaDataProvider();
  virtual ~MetaDataProvider();
  virtual const ClassMetaData* GetClassMetaData() const = 0;

 protected:
  [[nodiscard]] base::CallbackListSubscription AddPropertyChangedCallback(
      PropertyKey property,
      PropertyChangedCallback callback);
  void TriggerChangedCallback(PropertyKey property);

 private:
  using PropertyChangedVectors =
      std::map<PropertyKey, std::unique_ptr<PropertyChangedCallbacks>>;

  // Property Changed Callbacks ------------------------------------------------
  PropertyChangedVectors property_changed_vectors_;
};

}  // namespace metadata
}  // namespace ui

#endif  // UI_BASE_METADATA_METADATA_TYPES_H_
