// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_UNEXPORTABLE_KEYS_BACKGROUND_TASK_TYPE_H_
#define COMPONENTS_UNEXPORTABLE_KEYS_BACKGROUND_TASK_TYPE_H_

#include <string_view>

#include "base/component_export.h"

namespace unexportable_keys {

// LINT.IfChange(BackgroundTaskType)
// Enum containing all supported types of background TPM operations.
// These values are primarily used for histograms together with
// `GetBackgroundTaskTypeSuffixForHistograms()` below.
enum class BackgroundTaskType {
  kGetAllKeys,
  kGenerateKey,
  kFromWrappedKey,
  kSign,
  kDeleteKeys,
  kDeleteAllKeys,
};
// LINT.ThenChange(//tools/metrics/histograms/metadata/net/histograms.xml:UnexportableKeysBackgroundTaskType)

}  // namespace unexportable_keys

#endif  // COMPONENTS_UNEXPORTABLE_KEYS_BACKGROUND_TASK_TYPE_H_
