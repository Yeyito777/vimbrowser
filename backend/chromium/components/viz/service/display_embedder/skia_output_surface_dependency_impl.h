// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VIZ_SERVICE_DISPLAY_EMBEDDER_SKIA_OUTPUT_SURFACE_DEPENDENCY_IMPL_H_
#define COMPONENTS_VIZ_SERVICE_DISPLAY_EMBEDDER_SKIA_OUTPUT_SURFACE_DEPENDENCY_IMPL_H_

#include <memory>
#include <utility>

#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "components/viz/service/display/display_compositor_memory_and_task_controller.h"
#include "components/viz/service/viz_service_export.h"
#include "gpu/command_buffer/common/constants.h"
#include "gpu/command_buffer/service/sequence_id.h"
#include "gpu/ipc/common/surface_handle.h"
#include "ui/gl/gl_surface_format.h"

namespace base {
class SingleThreadTaskRunner;
}

class GURL;

namespace gl {
class GLSurface;
class Presenter;
}  // namespace gl

namespace gpu {
class GpuDriverBugWorkarounds;
class SharedContextState;
class SharedImageManager;
class SingleTaskSequence;
class SyncPointManager;
struct GpuFeatureInfo;
struct GpuPreferences;

namespace raster {
class GrShaderCache;
}
}  // namespace gpu

namespace viz {

class GpuServiceImpl;
class VulkanContextProvider;

class VIZ_SERVICE_EXPORT SkiaOutputSurfaceDependencyImpl {
 public:
  SkiaOutputSurfaceDependencyImpl(
      GpuServiceImpl* gpu_service_impl,
      gpu::SurfaceHandle surface_handle);

  SkiaOutputSurfaceDependencyImpl(const SkiaOutputSurfaceDependencyImpl&) =
      delete;
  SkiaOutputSurfaceDependencyImpl& operator=(
      const SkiaOutputSurfaceDependencyImpl&) = delete;

  ~SkiaOutputSurfaceDependencyImpl();

  std::unique_ptr<gpu::SingleTaskSequence> CreateSequence();
  gpu::SharedImageManager* GetSharedImageManager();
  gpu::SyncPointManager* GetSyncPointManager();
  const gpu::GpuDriverBugWorkarounds& GetGpuDriverBugWorkarounds();
  scoped_refptr<gpu::SharedContextState> GetSharedContextState();
  gpu::raster::GrShaderCache* GetGrShaderCache();
  VulkanContextProvider* GetVulkanContextProvider();
  const gpu::GpuPreferences& GetGpuPreferences() const;
  const gpu::GpuFeatureInfo& GetGpuFeatureInfo();
  bool IsOffscreen();
  gpu::SurfaceHandle GetSurfaceHandle();
  scoped_refptr<gl::GLSurface> CreateGLSurface(gl::GLSurfaceFormat format);
#if BUILDFLAG(IS_APPLE)
  scoped_refptr<gl::Presenter> CreatePresenter();
#endif
  scoped_refptr<base::SingleThreadTaskRunner> GetClientTaskRunner();
  void ScheduleGrContextCleanup();
  void ScheduleDelayedGPUTaskFromGPUThread(base::OnceClosure task);
  void DidLoseContext(gpu::error::ContextLostReason reason,
                      const GURL& active_url);

  void PostTaskToClientThread(base::OnceClosure closure) {
    GetClientTaskRunner()->PostTask(FROM_HERE, std::move(closure));
  }

 private:
  const raw_ptr<GpuServiceImpl> gpu_service_impl_;
  const gpu::SurfaceHandle surface_handle_;
  scoped_refptr<base::SingleThreadTaskRunner> client_thread_task_runner_;
};

}  // namespace viz

#endif  // COMPONENTS_VIZ_SERVICE_DISPLAY_EMBEDDER_SKIA_OUTPUT_SURFACE_DEPENDENCY_IMPL_H_
