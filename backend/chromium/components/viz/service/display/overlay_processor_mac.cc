// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/viz/service/display/overlay_processor_mac.h"

#include <utility>
#include <vector>

#include "base/trace_event/trace_event.h"
#include "build/build_config.h"
#include "components/viz/common/quads/solid_color_draw_quad.h"
#include "components/viz/service/display/display_resource_provider.h"
#include "components/viz/service/display/output_surface.h"
#include "ui/gfx/geometry/rect_conversions.h"

namespace viz {

namespace {

OverlayCandidate CreatePrimaryPlane(
    const OverlayProcessorMac::PrimaryPlaneParams& params) {
  OverlayCandidate overlay_plane;
  overlay_plane.is_root_render_pass = true;
  overlay_plane.transform = gfx::Transform();
  overlay_plane.is_opaque = params.is_opaque;
  overlay_plane.priority_hint = gfx::OverlayPriorityHint::kRegular;
  overlay_plane.display_rect = gfx::RectF(params.viewport_size);
  overlay_plane.resource_size_in_pixels = params.viewport_size;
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

}  // namespace

OverlayProcessorMac::OverlayProcessorMac() = default;

OverlayProcessorMac::~OverlayProcessorMac() = default;

gfx::Rect OverlayProcessorMac::GetAndResetOverlayDamage() {
  gfx::Rect result = ca_overlay_damage_rect_;
  ca_overlay_damage_rect_ = gfx::Rect();
  return result;
}

void OverlayProcessorMac::ProcessForOverlays(
    DisplayResourceProvider* resource_provider,
    AggregatedRenderPassList* render_passes,
    const PrimaryPlaneParams& primary_plane_params,
    OverlayCandidateList* candidates,
    gfx::Rect* damage_rect) {
  TRACE_EVENT0("viz", "OverlayProcessorMac::ProcessForOverlays");
  auto* render_pass = render_passes->back().get();

  // We could have surfaceless overlay but not ca overlay system on. In this
  // case we would still have the OutputSurfaceOverlayPlane.

  // First, try to use ProcessForCALayerOverlays to replace all DrawQuads in
  // |render_pass->quad_list| with CALayerOverlays in |candidates|.
  bool success = ca_layer_overlay_processor_.ProcessForCALayerOverlays(
      render_pass, resource_provider, gfx::RectF(render_pass->output_rect),
      candidates);
  if (success) {
    // Set |ca_overlay_damage_rect_| to be everything, so that the next
    // composite that we draw to the output surface will do a full re-draw.
    ca_overlay_damage_rect_ = render_pass->output_rect;

    // Everything in |render_pass->quad_list| has been moved over to
    // |candidates|. Ideally we would clear |render_pass->quad_list|, but some
    // RenderPass overlays still point into that list. So instead, to avoid
    // drawing the root RenderPass, we set |damage_rect| to be empty.
    *damage_rect = gfx::Rect();
  } else {
    ca_layer_overlay_processor_.PutForcedOverlayContentIntoUnderlays(
        resource_provider, render_pass, gfx::RectF(render_pass->output_rect),
        &render_pass->quad_list, candidates);

    // Mac doesn't use the plane_z_order field and it needs to have primary
    // plane last in the list of overlays.
    candidates->push_back(CreatePrimaryPlane(primary_plane_params));
  }
}

gfx::CALayerResult OverlayProcessorMac::GetCALayerErrorCode() const {
  return ca_layer_overlay_processor_.ca_layer_result();
}

}  // namespace viz
