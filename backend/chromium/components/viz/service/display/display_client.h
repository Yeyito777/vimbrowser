// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VIZ_SERVICE_DISPLAY_DISPLAY_CLIENT_H_
#define COMPONENTS_VIZ_SERVICE_DISPLAY_DISPLAY_CLIENT_H_

#include "build/build_config.h"
#include "components/viz/common/quads/aggregated_render_pass.h"
#include "gpu/ipc/common/surface_handle.h"

namespace gfx {
struct CALayerParams;
}  // namespace gfx

namespace viz {

class DisplayClient {
 public:
  virtual ~DisplayClient() = default;
  virtual void DisplayOutputSurfaceLost() = 0;
  // It is expected that |render_pass| would only be modified to insert debug
  // quads.
  virtual void DisplayWillDrawAndSwap(
      bool will_draw_and_swap,
      AggregatedRenderPassList* render_passes) = 0;
  virtual void DisplayDidDrawAndSwap() = 0;
  virtual void DisplayDidReceiveCALayerParams(
      const gfx::CALayerParams& ca_layer_params) = 0;
#if BUILDFLAG(IS_LINUX)
  virtual void DisplayDidCompleteSwapWithSize(const gfx::Size& pixel_size) = 0;
#endif
};

}  // namespace viz

#endif  // COMPONENTS_VIZ_SERVICE_DISPLAY_DISPLAY_CLIENT_H_
