// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/graphics/canvas_resource_provider.h"

#include <utility>

#include "gpu/command_buffer/common/shared_image_usage.h"
#include "third_party/blink/renderer/platform/graphics/canvas_resource.h"
#include "third_party/blink/renderer/platform/graphics/gpu/shared_gpu_context.h"

namespace blink {

scoped_refptr<gpu::ClientSharedImage> Canvas2DResourceProviderSharedImage::
    GetBackingClientSharedImageForTransferToWebGPU(
        gpu::SyncToken& internal_access_sync_token,
        bool& was_copy_performed) {
  // This may cause the current resource and all cached resources to become
  // unusable. WillDrawInternal() will detect this case, drop all cached
  // resources, and copy the current resource to a newly-created resource
  // which will by definition be usable.
  shared_image_usage_flags_.PutAll(gpu::SHARED_IMAGE_USAGE_WEBGPU_READ |
                                   gpu::SHARED_IMAGE_USAGE_WEBGPU_WRITE);

  DCHECK(is_accelerated_);

  if (IsGpuContextLost()) {
    return nullptr;
  }

  // End the internal write access before calling WillDrawInternal(), which
  // has a precondition that there should be no current write access on the
  // resource.
  EndWriteAccess();

  const CanvasResource* const original_resource = resource_.get();
  auto access = WillDrawInternal();
  was_copy_performed = resource_.get() != original_resource;

  // NOTE: The above invocation of WillDrawInternal() ensures that this
  // invocation of EndAccess() will generate a new sync token.
  resource_->EndAccess(std::move(access));
  internal_access_sync_token = resource_->sync_token();
  return resource_->GetClientSharedImage();
}

void Canvas2DResourceProviderSharedImage::TransferBackFromWebGPU(
    const gpu::SyncToken& webgpu_write_sync_token) {
  if (IsGpuContextLost()) {
    return;
  }

  resource()->EndExternalWrite(webgpu_write_sync_token);
}

std::unique_ptr<CanvasNon2DResourceProviderSharedImage>
CanvasNon2DResourceProviderSharedImage::CreateForWebGPU(
    gfx::Size size,
    viz::SharedImageFormat format,
    SkAlphaType alpha_type,
    const gfx::ColorSpace& color_space,
    gpu::SharedImageUsageSet shared_image_usage_flags,
    Delegate* delegate) {
  auto context_provider_wrapper = SharedGpuContext::ContextProviderWrapper();
  // The SharedImages created by this provider serve as a means of import/export
  // between VideoFrames/canvas and WebGPU, e.g.:
  // * Import from VideoFrames into WebGPU via CreateExternalTexture() (the
  //   WebGPU textures will then be read by clients)
  // * Export from WebGPU into a static bitmap image via
  //   GpuCanvasContext::{PaintRenderingResultsToSnapshot, GetImage}() (the
  //   export happens via the WebGPU interface)
  // Hence, both WEBGPU_READ and WEBGPU_WRITE usage are needed here.
  return CanvasNon2DResourceProviderSharedImage::Create(
      size, format, alpha_type, color_space,
      std::move(context_provider_wrapper),
      shared_image_usage_flags | gpu::SHARED_IMAGE_USAGE_WEBGPU_READ |
          gpu::SHARED_IMAGE_USAGE_WEBGPU_WRITE,
      delegate);
}

// For WebGpu RecyclableCanvasResource.
void CanvasNon2DResourceProviderSharedImage::
    OnAcquireRecyclableCanvasResource() {
  EnsureWriteAccess();
}
void CanvasNon2DResourceProviderSharedImage::OnDestroyRecyclableCanvasResource(
    const gpu::SyncToken& sync_token) {
  // RecyclableCanvasResource should be the only one that holds onto
  // |resource_|.
  DCHECK(resource()->HasOneRef());
  resource()->WaitSyncToken(sync_token);
}

void CanvasNon2DResourceProviderSharedImage::PrepareForWebGPUDummyMailbox() {
  if (resource()) {
    resource()->PrepareForWebGPUDummyMailbox();
  }
}

}  // namespace blink
