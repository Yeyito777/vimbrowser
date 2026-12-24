// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_BASE_METADATA_METADATA_HEADER_MACROS_H_
#define UI_BASE_METADATA_METADATA_HEADER_MACROS_H_

#include "ui/base/metadata/metadata_types.h"
#include "ui/base/metadata/metadata_utils.h"

// Declares a class' metadata record and its accessors. MetaData() can run
// while the records of derived classes are constant initialized.
#define METADATA_ACCESSORS_INTERNAL(class_name)                    \
  using kMetadataTag = class_name;                                 \
  static const ui::metadata::ClassMetaData kClassMetaData;         \
  static constexpr const ui::metadata::ClassMetaData* MetaData() { \
    return &kClassMetaData;                                        \
  }                                                                \
  const ui::metadata::ClassMetaData* GetClassMetaData() const override;

// Generate Metadata's accessor functions.
// This should be used in a header file of the View class or its subclasses.
#define METADATA_HEADER(new_class_name, ancestor_class_name)          \
  static_assert(ui::metadata::kHasClassMetadata<ancestor_class_name>, \
                #ancestor_class_name                                  \
                " doesn't implement metadata. Make "                  \
                "sure class publicly calls METADATA_HEADER in the "   \
                "declaration.");                                      \
                                                                      \
 public:                                                              \
  using kAncestorClass = ancestor_class_name;                         \
  METADATA_ACCESSORS_INTERNAL(new_class_name)                         \
                                                                      \
 private:  // NOLINTNEXTLINE

// A version of METADATA_HEADER for View, the root of the class hierarchy.
#define METADATA_HEADER_BASE(class_name)  \
  METADATA_ACCESSORS_INTERNAL(class_name) \
  std::string_view GetClassName() const

#endif  // UI_BASE_METADATA_METADATA_HEADER_MACROS_H_
