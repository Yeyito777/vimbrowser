// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_PRELOADING_PRELOAD_PIPELINE_INFO_IMPL_H_
#define CONTENT_BROWSER_PRELOADING_PRELOAD_PIPELINE_INFO_IMPL_H_

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/unguessable_token.h"
#include "content/common/content_export.h"
#include "content/public/browser/preload_pipeline_info.h"
#include "third_party/perfetto/include/perfetto/tracing/track.h"
#include "third_party/perfetto/include/perfetto/tracing/track_event_args.h"

namespace content {

class CONTENT_EXPORT PreloadPipelineInfoImpl final
    : public PreloadPipelineInfo {
 public:
  PreloadPipelineInfoImpl();

  // Not movable nor copyable.
  PreloadPipelineInfoImpl(PreloadPipelineInfoImpl&& other) = delete;
  PreloadPipelineInfoImpl& operator=(PreloadPipelineInfoImpl&& other) = delete;
  PreloadPipelineInfoImpl(const PreloadPipelineInfoImpl&) = delete;
  PreloadPipelineInfoImpl& operator=(const PreloadPipelineInfoImpl&) = delete;

  const perfetto::Track& GetTrack() const;
  perfetto::Flow GetFlow() const;

  const base::UnguessableToken& id() const { return id_; }

 private:
  friend class base::RefCounted<PreloadPipelineInfo>;

  ~PreloadPipelineInfoImpl() override;

  const base::UnguessableToken id_;

  const perfetto::Track track_;
};

}  // namespace content

#endif  // CONTENT_BROWSER_PRELOADING_PRELOAD_PIPELINE_INFO_IMPL_H_
