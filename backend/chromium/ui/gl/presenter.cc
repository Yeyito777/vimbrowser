// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gl/presenter.h"

#include "base/notimplemented.h"

namespace gl {

Presenter::Presenter() = default;
Presenter::~Presenter() = default;

#if BUILDFLAG(IS_APPLE)
bool Presenter::ScheduleCALayer(
    const ui::CARendererLayerParams& params,
    std::vector<gfx::MTLSharedEventFence> backpressure_fences) {
  NOTIMPLEMENTED();
  return false;
}
#endif

bool Presenter::Resize(const gfx::Size& size,
                       float scale_factor,
                       const gfx::ColorSpace& color_space,
                       bool has_alpha) {
  return true;
}

}  // namespace gl
