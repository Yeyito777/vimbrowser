// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/preloading/preload_pipeline_info_impl.h"

#include "base/trace_event/trace_event.h"

namespace content {

// static
scoped_refptr<PreloadPipelineInfo> PreloadPipelineInfo::Create() {
  return base::MakeRefCounted<PreloadPipelineInfoImpl>();
}

PreloadPipelineInfoImpl::PreloadPipelineInfoImpl()
    : id_(base::UnguessableToken::Create()),
      // We use `low` of `Token` because `perfetto::Track::FromPointer()`
      // crashes by a `DCHECK`. It looks `Tracing::Initialize()` to be not
      // called.
      track_(perfetto::Track::Global(id_.GetLowForSerialization())) {
  TRACE_EVENT_BEGIN("loading", "Navigational preload", track_);
}

PreloadPipelineInfoImpl::~PreloadPipelineInfoImpl() = default;

const perfetto::Track& PreloadPipelineInfoImpl::GetTrack() const {
  return track_;
}

perfetto::Flow PreloadPipelineInfoImpl::GetFlow() const {
  // Returns consistent flows in its lifecycle as `PreloadPipelineInfo` is
  // refcounted and not movable.

  return perfetto::Flow::FromPointer(
      const_cast<PreloadPipelineInfoImpl*>(this));
}

}  // namespace content
