// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/bindings/core/v8/v8_compile_hints_for_streaming.h"

#include "base/feature_list.h"
#include "base/metrics/histogram_functions.h"
#include "third_party/blink/public/common/features.h"
#include "third_party/blink/public/common/page/v8_compile_hints_histograms.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_local_compile_hints_consumer.h"
#include "third_party/blink/renderer/platform/loader/fetch/cached_metadata.h"

namespace blink::v8_compile_hints {
namespace {

static bool LocalCompileHintsEnabled() {
  return base::FeatureList::IsEnabled(features::kLocalCompileHints);
}

}  // namespace

CompileHintsForStreaming::Builder::Builder(
    v8_compile_hints::MagicCommentMode magic_comment_mode)
    : magic_comment_mode_(magic_comment_mode) {}

std::unique_ptr<CompileHintsForStreaming>
CompileHintsForStreaming::Builder::Build(
    scoped_refptr<CachedMetadata> hot_cached_metadata_for_local_compile_hints,
    bool has_hot_timestamp) && {
  // hot_cached_metadata_for_local_compile_hints != null implies
  // has_hot_timestamp.
  CHECK(!hot_cached_metadata_for_local_compile_hints || has_hot_timestamp);
  v8::ScriptCompiler::CompileOptions additional_compile_options =
      v8::ScriptCompiler::CompileOptions::kNoCompileOptions;
  if (magic_comment_mode_ ==
      v8_compile_hints::MagicCommentMode::kOnlyTopLevel) {
    additional_compile_options =
        v8::ScriptCompiler::kFollowCompileHintsMagicComment;
  } else if (magic_comment_mode_ ==
             v8_compile_hints::MagicCommentMode::kTopLevelAndFunctions) {
    additional_compile_options = v8::ScriptCompiler::CompileOptions(
        v8::ScriptCompiler::kFollowCompileHintsMagicComment |
        v8::ScriptCompiler::kFollowCompileHintsPerFunctionMagicComment);
  }

  if (LocalCompileHintsEnabled() &&
      hot_cached_metadata_for_local_compile_hints) {
    auto local_compile_hints_consumer =
        std::make_unique<v8_compile_hints::V8LocalCompileHintsConsumer>(
            hot_cached_metadata_for_local_compile_hints.get());
    if (local_compile_hints_consumer->IsRejected()) {
      return std::make_unique<CompileHintsForStreaming>(
          false, additional_compile_options, base::PassKey<Builder>());
    }
    // TODO(40286622): It's not clear what we should do if the resource is
    // not hot but we have compile hints. 1) Consume compile hints and
    // produce new ones (currently not possible in the API) and combine both
    // compile hints. 2) Ignore existing compile hints (we're anyway not
    // creating the code cache yet) and produce new ones.
    return std::make_unique<CompileHintsForStreaming>(
        std::move(local_compile_hints_consumer), additional_compile_options,
        base::PassKey<Builder>());
  }
  if (LocalCompileHintsEnabled()) {
    // For producing a local compile hints.
    return std::make_unique<CompileHintsForStreaming>(
        /*produce_compile_hints=*/true, additional_compile_options,
        base::PassKey<Builder>());
  }
  return std::make_unique<CompileHintsForStreaming>(
      /*produce_compile_hints=*/false, additional_compile_options,
      base::PassKey<Builder>());
}

CompileHintsForStreaming::CompileHintsForStreaming(
    bool produce_compile_hints,
    v8::ScriptCompiler::CompileOptions additional_compile_options,
    base::PassKey<Builder>)
    : compile_options_(produce_compile_hints
                           ? v8::ScriptCompiler::CompileOptions(
                                 v8::ScriptCompiler::kProduceCompileHints |
                                 additional_compile_options)
                           : additional_compile_options) {
  if (produce_compile_hints) {
    base::UmaHistogramEnumeration(kStatusHistogram,
                                  Status::kProduceCompileHintsStreaming);
  } else {
    base::UmaHistogramEnumeration(kStatusHistogram,
                                  Status::kNoCompileHintsStreaming);
  }
}

CompileHintsForStreaming::CompileHintsForStreaming(
    std::unique_ptr<V8LocalCompileHintsConsumer> local_compile_hints_consumer,
    v8::ScriptCompiler::CompileOptions additional_compile_options,
    base::PassKey<Builder>)
    : compile_options_(v8::ScriptCompiler::CompileOptions(
          v8::ScriptCompiler::kConsumeCompileHints |
          additional_compile_options)),
      local_compile_hints_consumer_(std::move(local_compile_hints_consumer)) {
  base::UmaHistogramEnumeration(kStatusHistogram,
                                Status::kConsumeLocalCompileHintsStreaming);
}

v8::CompileHintCallback CompileHintsForStreaming::GetCompileHintCallback()
    const {
  if (local_compile_hints_consumer_) {
    return V8LocalCompileHintsConsumer::GetCompileHint;
  }
  return nullptr;
}

void* CompileHintsForStreaming::GetCompileHintCallbackData() const {
  if (local_compile_hints_consumer_) {
    return local_compile_hints_consumer_.get();
  }
  return nullptr;
}

V8LocalCompileHintsConsumer*
CompileHintsForStreaming::GetV8LocalCompileHintsConsumerForTest() const {
  return local_compile_hints_consumer_.get();
}

}  // namespace blink::v8_compile_hints
