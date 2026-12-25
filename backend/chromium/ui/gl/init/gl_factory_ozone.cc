// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/check.h"
#include "base/trace_event/trace_event.h"
#include "ui/gl/gl_implementation.h"
#include "ui/gl/gl_surface.h"
#include "ui/gl/init/gl_factory.h"
#include "ui/ozone/public/gl_ozone.h"
#include "ui/ozone/public/ozone_platform.h"
#include "ui/ozone/public/surface_factory_ozone.h"

namespace gl {
namespace init {

namespace {

ui::GLOzone* GetGLOzone() {
  ui::GLOzone* gl_ozone = ui::OzonePlatform::GetInstance()
                              ->GetSurfaceFactoryOzone()
                              ->GetCurrentGLOzone();
  CHECK(gl_ozone);
  return gl_ozone;
}

}  // namespace

std::vector<GLImplementationParts> GetAllowedGLImplementations() {
  return {GLImplementationParts(kGLImplementationEGLANGLE)};
}

scoped_refptr<GLSurface> CreateViewGLSurface(GLDisplayEGL* display,
                                             gfx::AcceleratedWidget window) {
  TRACE_EVENT0("gpu", "gl::init::CreateViewGLSurface");
  return GetGLOzone()->CreateViewGLSurface(display, window);
}

scoped_refptr<GLSurface> CreateOffscreenGLSurface(GLDisplayEGL* display,
                                                  const gfx::Size& size) {
  TRACE_EVENT0("gpu", "gl::init::CreateOffscreenGLSurface");
  return GetGLOzone()->CreateOffscreenGLSurface(display, size);
}

}  // namespace init
}  // namespace gl
