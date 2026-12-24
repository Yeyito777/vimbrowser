// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_PUBLIC_BROWSER_PRELOAD_PIPELINE_INFO_H_
#define CONTENT_PUBLIC_BROWSER_PRELOAD_PIPELINE_INFO_H_

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "content/common/content_export.h"

namespace content {

// Identifies a prefetch in CDP events and traces.
class CONTENT_EXPORT PreloadPipelineInfo
    : public base::RefCounted<PreloadPipelineInfo> {
 public:
  static scoped_refptr<PreloadPipelineInfo> Create();

 protected:
  friend class base::RefCounted<PreloadPipelineInfo>;

  virtual ~PreloadPipelineInfo() = default;
};

}  // namespace content

#endif  // CONTENT_PUBLIC_BROWSER_PRELOAD_PIPELINE_INFO_H_
