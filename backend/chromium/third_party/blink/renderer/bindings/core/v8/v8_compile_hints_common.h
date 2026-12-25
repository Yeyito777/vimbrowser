// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_BINDINGS_CORE_V8_V8_COMPILE_HINTS_COMMON_H_
#define THIRD_PARTY_BLINK_RENDERER_BINDINGS_CORE_V8_V8_COMPILE_HINTS_COMMON_H_

#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/platform/runtime_enabled_features.h"
#include "v8/include/v8.h"

namespace blink {

class KURL;

namespace v8_compile_hints {

enum class MagicCommentMode {
  kNone = 0,
  kOnlyTopLevel = 1,
  kTopLevelAndFunctions = 2,
};

inline MagicCommentMode GetMagicCommentMode(
    ExecutionContext* execution_context) {
  if (RuntimeEnabledFeatures::
          JavaScriptCompileHintsPerFunctionMagicRuntimeEnabled(
              execution_context)) {
    return MagicCommentMode::kTopLevelAndFunctions;
  }
  return MagicCommentMode::kOnlyTopLevel;
}

uint32_t CombineHash(uint32_t script_name_hash, int position);

}  // namespace v8_compile_hints
}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_BINDINGS_CORE_V8_V8_COMPILE_HINTS_COMMON_H_
