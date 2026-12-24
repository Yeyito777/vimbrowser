// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_BASE_METADATA_METADATA_IMPL_MACROS_H_
#define UI_BASE_METADATA_METADATA_IMPL_MACROS_H_

#include "ui/base/metadata/metadata_types.h"

// Generate the implementation of the metadata accessors and the class' record.

#define METADATA_IMPL_INTERNAL(qualified_class_name, parent_meta_data)  \
  constinit const ui::metadata::ClassMetaData                           \
      qualified_class_name::kClassMetaData(#qualified_class_name,       \
                                           parent_meta_data);           \
                                                                        \
  const ui::metadata::ClassMetaData*                                    \
  qualified_class_name::GetClassMetaData() const {                      \
    return MetaData();                                                  \
  }

#define BEGIN_METADATA_BASE(class_name)                    \
  METADATA_IMPL_INTERNAL(class_name, nullptr)              \
                                                           \
  std::string_view class_name::GetClassName() const {      \
    return GetClassMetaData()->type_name();                \
  }

#define _BEGIN_NESTED_METADATA(outer_class, class_name) \
  METADATA_IMPL_INTERNAL(outer_class::class_name, kAncestorClass::MetaData())

#define _BEGIN_METADATA_SIMPLE(class_name) \
  METADATA_IMPL_INTERNAL(class_name, kAncestorClass::MetaData())

#define _GET_MD_MACRO_NAME(_1, _2, NAME, ...) NAME

// The following macro overloads the above macros. For most cases, only two
// parameters are used. In some instances when a class is nested within another
// class, the first parameter should be the outer scope with the remaining
// parameters same as the non-nested macro.

#define BEGIN_METADATA(class_name, ...)                                 \
  _GET_MD_MACRO_NAME(class_name, ##__VA_ARGS__, _BEGIN_NESTED_METADATA, \
                     _BEGIN_METADATA_SIMPLE)                            \
  (class_name, ##__VA_ARGS__)

#define END_METADATA

#endif  // UI_BASE_METADATA_METADATA_IMPL_MACROS_H_
