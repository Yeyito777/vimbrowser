// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/check_op.h"
#include "base/notreached.h"
#include "ui/gl/gl_bindings.h"
#include "ui/gl/gl_display_egl_util.h"
#include "ui/gl/gl_gl_api_implementation.h"
#include "ui/gl/gl_surface.h"
#include "ui/gl/gl_utils.h"
#include "ui/gl/init/gl_display_initializer.h"
#include "ui/gl/init/gl_initializer.h"
#include "ui/gl/init/ozone_util.h"
#include "ui/ozone/public/ozone_platform.h"

namespace gl {
namespace init {

GLDisplayEGL* InitializeGLOneOffPlatform() {
  if (HasGLOzone()) {
    GLDisplayEglUtil::SetInstance(
        ui::OzonePlatform::GetInstance()->GetGLDisplayEglUtil());
    bool supports_angle = false;
    std::vector<gl::DisplayType> init_displays;
    GetDisplayInitializationParams(&supports_angle, &init_displays);
    return GetGLOzone()->InitializeGLOneOffPlatform(supports_angle,
                                                    init_displays);
  }

  NOTREACHED();
}

bool InitializeStaticGLBindings(GLImplementationParts implementation) {
  // Prevent reinitialization with a different implementation.
  DCHECK_EQ(kGLImplementationNone, GetGLImplementation());

  if (HasGLOzone(implementation)) {
    return GetGLOzone(implementation)
        ->InitializeStaticGLBindings(implementation);
  }

  NOTREACHED();
}

void ShutdownGLPlatform(GLDisplayEGL* display) {
  if (HasGLOzone()) {
    GetGLOzone()->ShutdownGL(display);
    return;
  }

  ClearBindingsGL();
}

}  // namespace init
}  // namespace gl
