// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gl/init/gl_factory.h"

#include "base/notreached.h"
#include "base/trace_event/trace_event.h"
#include "ui/gl/gl_implementation.h"
#include "ui/gl/gl_surface.h"
#include "ui/gl/gl_surface_egl.h"

namespace gl {
namespace init {

std::vector<GLImplementationParts> GetAllowedGLImplementations() {
  std::vector<GLImplementationParts> impls;
  impls.emplace_back(gl::ANGLEImplementation::kOpenGL);
  impls.emplace_back(gl::ANGLEImplementation::kMetal);
  impls.emplace_back(gl::ANGLEImplementation::kSwiftShader);
  return impls;
}

scoped_refptr<GLSurface> CreateOffscreenGLSurface(GLDisplayEGL* display,
                                                  const gfx::Size& size) {
  TRACE_EVENT0("gpu", "gl::init::CreateOffscreenGLSurface");
  switch (GetGLImplementation()) {
    case kGLImplementationEGLANGLE: {
      if (display->IsEGLSurfacelessContextSupported() && size.width() == 0 &&
          size.height() == 0) {
        return InitializeGLSurface(new SurfacelessEGL(display, size));
      } else {
        return InitializeGLSurface(new PbufferGLSurfaceEGL(display, size));
      }
    }
    default:
      NOTREACHED();
  }
}

}  // namespace init
}  // namespace gl
