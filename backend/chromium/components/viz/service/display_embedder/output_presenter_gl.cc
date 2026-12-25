// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/viz/service/display_embedder/output_presenter_gl.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/task/single_thread_task_runner.h"
#include "build/build_config.h"
#include "components/viz/service/display_embedder/skia_output_surface_dependency_impl.h"
#include "gpu/command_buffer/service/shared_context_state.h"
#include "ui/display/types/display_snapshot.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rrect_f.h"
#include "ui/gfx/overlay_transform.h"
#include "ui/gl/gl_fence.h"
#include "ui/gl/presenter.h"

namespace viz {

OutputPresenterGL::OutputPresenterGL(scoped_refptr<gl::Presenter> presenter,
                                     SkiaOutputSurfaceDependencyImpl* deps)
    : presenter_(presenter), dependency_(deps) {}

OutputPresenterGL::~OutputPresenterGL() = default;

void OutputPresenterGL::InitializeCapabilities(
    OutputSurface::Capabilities* capabilities) {
  capabilities->supports_post_sub_buffer = true;

  // Set supports_surfaceless to enable overlays.
  capabilities->supports_surfaceless = true;
  // We expect origin of buffers is at top left.
  capabilities->output_surface_origin = gfx::SurfaceOrigin::kTopLeft;
  // The Presenter does not wait for GPU fences by itself.
  capabilities->present_requires_make_current = true;

  // TODO(crbug.com/40141277): only add supported formats base on
  // platform, driver, etc.
  capabilities->sk_color_type_map[SinglePlaneFormat::kBGR_565] =
      kRGB_565_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kRGBA_4444] =
      kARGB_4444_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kRGBX_8888] =
      kRGB_888x_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kRGBA_8888] =
      kRGBA_8888_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kBGRX_8888] =
      kBGRA_8888_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kBGRA_8888] =
      kBGRA_8888_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kBGRA_1010102] =
      kBGRA_1010102_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kRGBA_1010102] =
      kRGBA_1010102_SkColorType;
  capabilities->sk_color_type_map[SinglePlaneFormat::kRGBA_F16] =
      kRGBA_F16_SkColorType;
}

bool OutputPresenterGL::Reshape(const ReshapeParams& params) {
  const gfx::Size size = params.GfxSize();
  const bool has_alpha = !params.image_info.isOpaque();
  return presenter_->Resize(size, params.device_scale_factor,
                            params.color_space, has_alpha);
}

void OutputPresenterGL::Present(SwapCompletionCallback completion_callback,
                                BufferPresentedCallback presentation_callback,
                                gfx::FrameData data) {
  presenter_->Present(std::move(completion_callback),
                      std::move(presentation_callback), data);
}

void OutputPresenterGL::ScheduleOverlayPlane(
    const OutputPresenter::OverlayPlaneCandidate& overlay_plane_candidate,
    ScopedOverlayAccess* access) {
  gfx::ScopedIOSurface io_surface;
  gfx::ColorSpace io_surface_color_space;
  std::vector<gfx::MTLSharedEventFence> backpressure_fences;
  if (access) {
    io_surface = access->GetIOSurface();
    io_surface_color_space = access->representation()->color_space();
    backpressure_fences = access->GetBackpressureFences();
  }
  presenter_->ScheduleCALayer(
      ui::CARendererLayerParams(
          overlay_plane_candidate.clip_rect.has_value(),
          overlay_plane_candidate.clip_rect.value_or(gfx::Rect()),
          overlay_plane_candidate.rounded_corners,
          overlay_plane_candidate.sorting_context_id,
          std::get<gfx::Transform>(overlay_plane_candidate.transform),
          io_surface, io_surface_color_space, overlay_plane_candidate.uv_rect,
          gfx::ToEnclosingRect(overlay_plane_candidate.display_rect),
          overlay_plane_candidate.color.value_or(SkColors::kTransparent),
          overlay_plane_candidate.edge_aa_mask, overlay_plane_candidate.opacity,
          overlay_plane_candidate.nearest_neighbor_filter,
          overlay_plane_candidate.hdr_metadata,
          overlay_plane_candidate.protected_video_type,
          overlay_plane_candidate.is_render_pass_draw_quad),
      std::move(backpressure_fences));
}

void OutputPresenterGL::SetVSyncDisplayID(int64_t display_id) {
  presenter_->SetVSyncDisplayID(display_id);
}

#if BUILDFLAG(IS_APPLE)
void OutputPresenterGL::SetMaxPendingSwaps(int max_pending_swaps) {
  presenter_->SetMaxPendingSwaps(max_pending_swaps);
}
#endif

}  // namespace viz
