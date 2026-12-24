// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/viz/privileged/cpp/renderer_settings_mojom_traits.h"

#include "build/build_config.h"

#if BUILDFLAG(IS_ANDROID)
#include "ui/gfx/mojom/color_space_mojom_traits.h"
#endif

namespace mojo {

// static
bool StructTraits<viz::mojom::DebugRendererSettingsDataView,
                  viz::DebugRendererSettings>::
    Read(viz::mojom::DebugRendererSettingsDataView data,
         viz::DebugRendererSettings* out) {
  out->tint_composited_content = data.tint_composited_content();
  out->tint_composited_content_modulate =
      data.tint_composited_content_modulate();
  out->show_overdraw_feedback = data.show_overdraw_feedback();
  out->show_aggregated_damage = data.show_aggregated_damage();
  return true;
}

// static
bool StructTraits<viz::mojom::RendererSettingsDataView, viz::RendererSettings>::
    Read(viz::mojom::RendererSettingsDataView data,
         viz::RendererSettings* out) {
  out->allow_antialiasing = data.allow_antialiasing();
  out->partial_swap_enabled = data.partial_swap_enabled();
  out->slow_down_compositing_scale_factor =
      data.slow_down_compositing_scale_factor();
  out->auto_resize_output_surface = data.auto_resize_output_surface();

#if BUILDFLAG(IS_MAC)
  out->display_id = data.display_id();
#endif

  return true;
}

}  // namespace mojo
