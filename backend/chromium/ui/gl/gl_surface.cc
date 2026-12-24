// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gl/gl_surface.h"

#include "base/check.h"
#include "base/notimplemented.h"
#include "ui/gfx/swap_result.h"
#include "ui/gl/gl_context.h"

namespace gl {

namespace {

constinit thread_local GLSurface* current_surface = nullptr;

}  // namespace

// static

GLSurface::GLSurface() = default;

bool GLSurface::Initialize() {
  return true;
}

bool GLSurface::Resize(const gfx::Size& size,
                       float scale_factor,
                       const gfx::ColorSpace& color_space,
                       bool has_alpha) {
  NOTIMPLEMENTED();
  return false;
}

bool GLSurface::SupportsPostSubBuffer() {
  return false;
}

gfx::SwapResult GLSurface::PostSubBuffer(int x,
                                         int y,
                                         int width,
                                         int height,
                                         PresentationCallback callback,
                                         gfx::FrameData data) {
  return gfx::SwapResult::SWAP_FAILED;
}

bool GLSurface::OnMakeCurrent(GLContext* context) {
  return true;
}

GLDisplayEGL* GLSurface::GetGLDisplay() {
  NOTIMPLEMENTED();
  return NULL;
}

void* GLSurface::GetConfig() {
  NOTIMPLEMENTED();
  return NULL;
}

void GLSurface::SetVSyncEnabled(bool enabled) {}

bool GLSurface::IsSurfaceless() const {
  return false;
}

gfx::SurfaceOrigin GLSurface::GetOrigin() const {
  return gfx::SurfaceOrigin::kBottomLeft;
}

GLSurface* GLSurface::GetCurrent() {
  return current_surface;
}

GLSurface::~GLSurface() {
  // InvalidateWeakPtrs should be called from the most concrete class.
  CHECK(!weak_ptr_factory_.HasWeakPtrs());
  if (GetCurrent() == this) {
    ClearCurrent();
  }
}

void GLSurface::ClearCurrent() {
  current_surface = nullptr;
}

void GLSurface::SetCurrent() {
  current_surface = this;
}

base::WeakPtr<GLSurface> GLSurface::AsWeakPtr() {
  return weak_ptr_factory_.GetWeakPtr();
}

void GLSurface::InvalidateWeakPtrs() {
  weak_ptr_factory_.InvalidateWeakPtrs();
}

bool GLSurface::HasWeakPtrs() {
  return weak_ptr_factory_.HasWeakPtrs();
}

scoped_refptr<GLSurface> InitializeGLSurface(scoped_refptr<GLSurface> surface) {
  if (!surface->Initialize()) {
    return nullptr;
  }
  return surface;
}

}  // namespace gl
