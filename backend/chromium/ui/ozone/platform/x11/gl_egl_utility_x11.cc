// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/ozone/platform/x11/gl_egl_utility_x11.h"

#include <algorithm>

#include "ui/gfx/x/connection.h"
#include "ui/gfx/x/visual_manager.h"

#ifndef EGL_ANGLE_x11_visual
#define EGL_ANGLE_x11_visual 1
#define EGL_X11_VISUAL_ID_ANGLE 0x33A3
#endif /* EGL_ANGLE_x11_visual */

#ifndef EGL_PLATFORM_ANGLE_NATIVE_PLATFORM_TYPE_ANGLE
#define EGL_PLATFORM_ANGLE_NATIVE_PLATFORM_TYPE_ANGLE 0x348F
#endif

#ifndef EGL_PLATFORM_ANGLE_DEVICE_TYPE_SWIFTSHADER_ANGLE
#define EGL_PLATFORM_ANGLE_DEVICE_TYPE_SWIFTSHADER_ANGLE 0x3487
#endif

#ifndef EGL_EXT_platform_x11
#define EGL_EXT_platform_x11 1
#define EGL_PLATFORM_X11_EXT 0x31D5
#endif /* EGL_EXT_platform_x11 */

namespace ui {

GLEGLUtilityX11::GLEGLUtilityX11() = default;
GLEGLUtilityX11::~GLEGLUtilityX11() = default;

void GLEGLUtilityX11::GetPlatformExtraDisplayAttribs(
    EGLenum platform_type,
    std::vector<EGLAttrib>* attributes) {
  // The SwiftShader backend doesn't use the visual, and may run without X11
  // where we can't get it anyway.
  if (!std::ranges::contains(
          *attributes, EGL_PLATFORM_ANGLE_DEVICE_TYPE_SWIFTSHADER_ANGLE)) {
    x11::VisualId visual_id;
    x11::Connection::Get()->GetOrCreateVisualManager().ChooseVisualForWindow(
        true, &visual_id, nullptr, nullptr, nullptr);
    attributes->push_back(EGL_X11_VISUAL_ID_ANGLE);
    attributes->push_back(static_cast<EGLAttrib>(visual_id));
    attributes->push_back(EGL_PLATFORM_ANGLE_NATIVE_PLATFORM_TYPE_ANGLE);
    attributes->push_back(EGL_PLATFORM_X11_EXT);
  }
}

void GLEGLUtilityX11::ChoosePlatformCustomAlphaAndBufferSize(
    EGLint* alpha_size,
    EGLint* buffer_size) {
  uint8_t depth;
  x11::Connection::Get()->GetOrCreateVisualManager().ChooseVisualForWindow(
      true, nullptr, &depth, nullptr, nullptr);
  *buffer_size = depth;
  *alpha_size = *buffer_size == 32 ? 8 : 0;
}

}  // namespace ui
