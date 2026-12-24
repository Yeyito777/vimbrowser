// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/public/web/extension_script_streamer.h"

#include "base/time/time.h"
#include "third_party/blink/public/platform/scheduler/web_agent_group_scheduler.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/renderer/bindings/core/v8/script_streamer.h"
#include "third_party/blink/renderer/core/inspector/inspector_trace_events.h"
#include "third_party/blink/renderer/platform/scheduler/public/worker_pool.h"
#include "third_party/blink/renderer/platform/wtf/cross_thread_copier.h"
#include "third_party/blink/renderer/platform/wtf/cross_thread_copier_base.h"
#include "third_party/blink/renderer/platform/wtf/cross_thread_copier_std.h"
#include "third_party/blink/renderer/platform/wtf/cross_thread_functional.h"

namespace blink {

ExtensionScriptStreamer::ExtensionScriptStreamer(
    scoped_refptr<BackgroundInlineScriptStreamer>
        background_inline_script_streamer)
    : background_inline_script_streamer_(
          std::move(background_inline_script_streamer)) {}

InlineScriptStreamer* ExtensionScriptStreamer::GetInlineScriptStreamer() const {
  if (background_inline_script_streamer_.IsNull()) {
    return nullptr;
  }
  return MakeGarbageCollected<InlineScriptStreamer>(
      background_inline_script_streamer_.Get());
}

ExtensionScriptStreamer::~ExtensionScriptStreamer() {
  background_inline_script_streamer_.Reset();
}

ExtensionScriptStreamer::ExtensionScriptStreamer(
    const ExtensionScriptStreamer& other) {
  background_inline_script_streamer_ = other.background_inline_script_streamer_;
}

}  // namespace blink
