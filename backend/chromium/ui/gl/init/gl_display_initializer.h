// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_GL_INIT_GL_DISPLAY_INITIALIZER_H_
#define UI_GL_INIT_GL_DISPLAY_INITIALIZER_H_

#include "ui/gl/gl_display.h"
#include "ui/gl/init/gl_init_export.h"

namespace gl::init {

GL_INIT_EXPORT bool InitializeDisplay(GLDisplayEGL* display,
                                      EGLNativeDisplayType native_display);

}  // namespace gl::init

#endif  // UI_GL_INIT_GL_DISPLAY_INITIALIZER_H_
