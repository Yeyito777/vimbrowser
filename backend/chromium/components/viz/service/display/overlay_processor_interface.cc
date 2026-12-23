// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/viz/service/display/overlay_processor_interface.h"

#include "build/build_config.h"
#include "components/viz/service/display/overlay_processor_stub.h"
#include "ui/gfx/geometry/rrect_f.h"
#include "ui/gfx/overlay_priority_hint.h"

#if BUILDFLAG(IS_APPLE)
#include "components/viz/service/display/overlay_processor_mac.h"
#endif

namespace viz {

std::unique_ptr<OverlayProcessorInterface>
OverlayProcessorInterface::CreateOverlayProcessor(
    gpu::SurfaceHandle surface_handle) {
#if BUILDFLAG(IS_APPLE)
  // If we are offscreen, we don't have overlay support.
  if (surface_handle != gpu::kNullSurfaceHandle) {
    return std::make_unique<OverlayProcessorMac>();
  }
#endif
  return std::make_unique<OverlayProcessorStub>();
}

bool OverlayProcessorInterface::DisableSplittingQuads() const {
  return false;
}

OverlayCandidate OverlayProcessorInterface::CreatePrimaryPlane(
    const PrimaryPlaneParams& params) {
  OverlayCandidate overlay_plane;
  overlay_plane.is_root_render_pass = true;
#if BUILDFLAG(IS_APPLE)
  overlay_plane.transform = gfx::Transform();
#else
  overlay_plane.transform = gfx::OverlayTransform::OVERLAY_TRANSFORM_NONE;
#endif
  overlay_plane.is_opaque = params.is_opaque;
  overlay_plane.opacity = 1.0f;
  overlay_plane.priority_hint = gfx::OverlayPriorityHint::kRegular;
  overlay_plane.rounded_corners = gfx::RRectF();

  // Adjust transformation and display_rect based on display rotation.
  overlay_plane.display_rect = gfx::RectF(params.viewport_size);
  overlay_plane.resource_size_in_pixels = params.resource_size_in_pixels;
  overlay_plane.uv_rect = gfx::RectF(
      0.f, 0.f,
      overlay_plane.display_rect.width() /
          static_cast<float>(overlay_plane.resource_size_in_pixels.width()),
      overlay_plane.display_rect.height() /
          static_cast<float>(overlay_plane.resource_size_in_pixels.height()));

  overlay_plane.format = params.si_format;
  overlay_plane.color_space = params.color_space;

  if (params.supports_hdr) {
    overlay_plane.hdr_metadata.extended_range.emplace();
    // TODO(crbug.com/40263227): Track the actual brightness of the
    // content. For now, assume that all HDR content is 1,000 nits.
    overlay_plane.hdr_metadata.extended_range->desired_headroom =
        gfx::HdrMetadataExtendedRange::kDefaultHdrHeadroom;
  }

  return overlay_plane;
}

gfx::CALayerResult OverlayProcessorInterface::GetCALayerErrorCode() const {
  return gfx::kCALayerSuccess;
}

}  // namespace viz
