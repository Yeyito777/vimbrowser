// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VIZ_SERVICE_DISPLAY_OVERLAY_PROCESSOR_MAC_H_
#define COMPONENTS_VIZ_SERVICE_DISPLAY_OVERLAY_PROCESSOR_MAC_H_

#include "components/viz/common/quads/aggregated_render_pass.h"
#include "components/viz/common/resources/shared_image_format.h"
#include "components/viz/service/display/ca_layer_overlay.h"
#include "components/viz/service/display/overlay_candidate.h"
#include "components/viz/service/viz_service_export.h"
#include "ui/gfx/ca_layer_result.h"
#include "ui/gfx/color_space.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"

namespace viz {
class DisplayResourceProvider;

// This class is called inside the DirectRenderer to separate the contents that
// should be sent into CoreAnimation and the contents that requires compositing
// from the DirectRenderer.
class VIZ_SERVICE_EXPORT OverlayProcessorMac {
 public:
  struct PrimaryPlaneParams {
    const gfx::Size viewport_size;
    bool supports_hdr = false;
    bool is_opaque = false;

    const SharedImageFormat si_format;
    const gfx::ColorSpace color_space;
  };

  OverlayProcessorMac();

  OverlayProcessorMac(const OverlayProcessorMac&) = delete;
  OverlayProcessorMac& operator=(const OverlayProcessorMac&) = delete;

  ~OverlayProcessorMac();

  gfx::Rect GetAndResetOverlayDamage();

  // Attempt to replace quads from the specified root render pass with overlays
  // or CALayers. This must be called every frame.
  void ProcessForOverlays(DisplayResourceProvider* resource_provider,
                          AggregatedRenderPassList* render_passes,
                          const PrimaryPlaneParams& primary_plane_params,
                          OverlayCandidateList* overlay_candidates,
                          gfx::Rect* damage_rect);

  gfx::CALayerResult GetCALayerErrorCode() const;

 private:
  // The damage that should be added the next frame for drawing to the output
  // surface.
  gfx::Rect ca_overlay_damage_rect_;

  // TODO(weiliangc): Eventually fold the CaLayerOverlayProcessor into this
  // class.
  CALayerOverlayProcessor ca_layer_overlay_processor_;
};

}  // namespace viz

#endif  // COMPONENTS_VIZ_SERVICE_DISPLAY_OVERLAY_PROCESSOR_MAC_H_
