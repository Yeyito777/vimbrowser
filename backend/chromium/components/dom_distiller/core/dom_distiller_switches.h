// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_DOM_DISTILLER_CORE_DOM_DISTILLER_SWITCHES_H_
#define COMPONENTS_DOM_DISTILLER_CORE_DOM_DISTILLER_SWITCHES_H_

#include "base/command_line.h"
#include "base/component_export.h"

namespace switches {

// Switch to enable the distillability service on the renderer.
COMPONENT_EXPORT(DOM_DISTILLER_FEATURES)
extern const char kEnableDistillabilityService[];

// Switch to enable specific heuristics for detecting if a page is distillable
// or not.
COMPONENT_EXPORT(DOM_DISTILLER_FEATURES)
extern const char kReaderModeHeuristics[];

namespace reader_mode_heuristics {
COMPONENT_EXPORT(DOM_DISTILLER_FEATURES) extern const char kNone[];
}  // namespace reader_mode_heuristics

}  // namespace switches

#endif  // COMPONENTS_DOM_DISTILLER_CORE_DOM_DISTILLER_SWITCHES_H_
