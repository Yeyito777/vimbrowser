// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VIZ_SERVICE_DEBUGGER_VIZ_DEBUGGER_H_
#define COMPONENTS_VIZ_SERVICE_DEBUGGER_VIZ_DEBUGGER_H_

#include <memory>
#include <string>

#include "base/trace_event/trace_event.h"
#include "components/viz/service/viz_service_export.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

// Draws rectangles and text of a frame into the trace, in the category
// "disabled-by-default-viz.visual_debugger".

namespace viz {

VIZ_SERVICE_EXPORT std::unique_ptr<base::trace_event::ConvertableToTraceFormat>
DrawRectToTraceValue(const gfx::Vector2dF& pos,
                     const gfx::SizeF& size,
                     const std::string& text);

}  // namespace viz

#define VIZ_DEBUGGER_TRACING_CATEGORY "viz.visual_debugger"

#define DBG_TRACING(enabled)          \
  TRACE_EVENT_CATEGORY_GROUP_ENABLED( \
      TRACE_DISABLED_BY_DEFAULT(VIZ_DEBUGGER_TRACING_CATEGORY), (&enabled))

#define DBG_DRAW_IMPL(anno, pos, size, text)                          \
  TRACE_EVENT_INSTANT1(                                               \
      TRACE_DISABLED_BY_DEFAULT(VIZ_DEBUGGER_TRACING_CATEGORY), anno, \
      TRACE_EVENT_FLAG_NONE, "args",                                  \
      viz::DrawRectToTraceValue(pos, size, text))

#define DBG_DRAW_RECT(anno, rect)                                           \
  DBG_DRAW_IMPL(anno, gfx::Vector2dF(rect.origin().x(), rect.origin().y()), \
                gfx::SizeF(rect.size()), "")

#define DBG_DRAW_TEXT(anno, pos, text)                                      \
  DBG_DRAW_IMPL(anno, gfx::Vector2dF(pos.x(), pos.y()), gfx::SizeF(-1, -1), \
                text)

#endif  // COMPONENTS_VIZ_SERVICE_DEBUGGER_VIZ_DEBUGGER_H_
