// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VIZ_SERVICE_FRAME_SINKS_GMB_VIDEO_FRAME_POOL_CONTEXT_PROVIDER_IMPL_H_
#define COMPONENTS_VIZ_SERVICE_FRAME_SINKS_GMB_VIDEO_FRAME_POOL_CONTEXT_PROVIDER_IMPL_H_

#include <memory>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "components/viz/service/viz_service_export.h"
#include "media/video/renderable_mappable_shared_image_video_frame_pool.h"

namespace viz {

class GpuServiceImpl;

class VIZ_SERVICE_EXPORT GmbVideoFramePoolContextProviderImpl {
 public:
  explicit GmbVideoFramePoolContextProviderImpl(GpuServiceImpl* gpu_service);

  GmbVideoFramePoolContextProviderImpl(
      const GmbVideoFramePoolContextProviderImpl& other) = delete;
  GmbVideoFramePoolContextProviderImpl& operator=(
      const GmbVideoFramePoolContextProviderImpl& other) = delete;

  ~GmbVideoFramePoolContextProviderImpl();

  std::unique_ptr<media::RenderableMappableSharedImageVideoFramePool::Context>
  CreateContext(base::OnceClosure on_context_lost);

 private:
  const raw_ptr<GpuServiceImpl> gpu_service_;
};

}  // namespace viz

#endif  // COMPONENTS_VIZ_SERVICE_FRAME_SINKS_GMB_VIDEO_FRAME_POOL_CONTEXT_PROVIDER_IMPL_H_
