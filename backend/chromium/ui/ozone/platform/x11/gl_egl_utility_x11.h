// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_OZONE_PLATFORM_X11_GL_EGL_UTILITY_X11_H_
#define UI_OZONE_PLATFORM_X11_GL_EGL_UTILITY_X11_H_

#include <vector>

#include "ui/gl/gl_display_egl_util.h"

namespace ui {

class GLEGLUtilityX11 : public gl::GLDisplayEglUtil {
 public:
  GLEGLUtilityX11();
  ~GLEGLUtilityX11() override;
  GLEGLUtilityX11(const GLEGLUtilityX11& util) = delete;
  GLEGLUtilityX11& operator=(const GLEGLUtilityX11& util) = delete;

  // gl::GLDisplayEglUtil:
  void GetPlatformExtraDisplayAttribs(
      EGLenum platform_type,
      std::vector<EGLAttrib>* attributes) override;
  void ChoosePlatformCustomAlphaAndBufferSize(EGLint* alpha_size,
                                              EGLint* buffer_size) override;
};

}  // namespace ui

#endif  // UI_OZONE_PLATFORM_X11_GL_EGL_UTILITY_X11_H_
