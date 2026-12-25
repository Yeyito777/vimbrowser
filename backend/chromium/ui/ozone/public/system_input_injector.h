// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_OZONE_PUBLIC_SYSTEM_INPUT_INJECTOR_H_
#define UI_OZONE_PUBLIC_SYSTEM_INPUT_INJECTOR_H_

#include "base/component_export.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/dom/keycode_converter.h"

namespace gfx {
class PointF;
}  // namespace gfx

namespace ui {

// Interface exposed for remoting to convert its events from the network to
// native events.
class COMPONENT_EXPORT(OZONE) SystemInputInjector {
 public:
  SystemInputInjector() = default;

  SystemInputInjector(const SystemInputInjector&) = delete;
  SystemInputInjector& operator=(const SystemInputInjector&) = delete;

  virtual ~SystemInputInjector() = default;

  // Set the device id that will be used for all the generated events.
  // The device id is set to |ui::ED_UNKNOWN_DEVICE| by default.
  virtual void SetDeviceId(int device_id) = 0;

  // Moves the cursor on the screen and generates the corresponding MouseMove or
  // MouseDragged event.  |location| is in physical screen coordinates,
  // independent of the scale factor and the display rotation settings.
  virtual void MoveCursorTo(const gfx::PointF& location) = 0;
};

}  // namespace ui

#endif  // UI_OZONE_PUBLIC_SYSTEM_INPUT_INJECTOR_H_
