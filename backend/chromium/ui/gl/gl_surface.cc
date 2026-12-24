// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gl/gl_surface.h"

#include <array>
#include <vector>

#include "base/check.h"
#include "base/containers/heap_array.h"
#include "base/logging.h"
#include "ui/gfx/swap_result.h"
#include "ui/gl/egl_util.h"
#include "ui/gl/gl_bindings.h"
#include "ui/gl/gl_context.h"
#include "ui/gl/gl_display_egl_util.h"

using ui::GetLastEGLErrorString;

namespace gl {

namespace {

constinit thread_local GLSurface* current_surface = nullptr;

bool ValidateEglConfig(EGLDisplay display,
                       const EGLint* config_attribs,
                       EGLint* num_configs) {
  if (!eglChooseConfig(display, config_attribs, NULL, 0, num_configs)) {
    LOG(ERROR) << "eglChooseConfig failed with error "
               << GetLastEGLErrorString();
    return false;
  }
  if (*num_configs == 0) {
    return false;
  }
  return true;
}

EGLConfig ChooseConfig(EGLDisplay display,
                       bool surfaceless,
                       bool offscreen,
                       EGLint visual_id) {
  // Choose an EGL configuration.
  // On X this is only used for PBuffer surfaces.

  std::vector<EGLint> renderable_types;
  renderable_types.push_back(EGL_OPENGL_ES3_BIT);
  renderable_types.push_back(EGL_OPENGL_ES2_BIT);

  EGLint alpha_size = 8;
  EGLint buffer_size = 32;

  // Some platforms (eg. X11) may want to set custom values for alpha and buffer
  // sizes.
  if (auto* util = GLDisplayEglUtil::GetInstance()) {
    util->ChoosePlatformCustomAlphaAndBufferSize(&alpha_size, &buffer_size);
  }

  EGLint surface_type = EGL_DONT_CARE;
  if (!surfaceless) {
    if (offscreen) {
      surface_type = EGL_PBUFFER_BIT;
    } else {
      surface_type = EGL_WINDOW_BIT | EGL_PBUFFER_BIT;
    }
  }

  for (auto renderable_type : renderable_types) {
    const auto config_attribs = std::to_array<EGLint>(
        {EGL_BUFFER_SIZE, buffer_size, EGL_ALPHA_SIZE, alpha_size,
         EGL_BLUE_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_RED_SIZE, 8,
         EGL_RENDERABLE_TYPE, renderable_type, EGL_SURFACE_TYPE, surface_type,
         EGL_NONE});

    EGLint num_configs;
    EGLint config_size = 1;
    EGLConfig config = nullptr;
    EGLConfig* config_data = &config;
    // Validate if there are any configs for given attribs.
    if (!ValidateEglConfig(display, config_attribs.data(), &num_configs)) {
      // Try the next renderable_type
      continue;
    }

    auto matching_configs = base::HeapArray<EGLConfig>::Uninit(num_configs);
    if (visual_id >= 0) {
      config_size = num_configs;
      config_data = matching_configs.data();
    }

    if (!eglChooseConfig(display, config_attribs.data(), config_data,
                         config_size, &num_configs)) {
      LOG(ERROR) << "eglChooseConfig failed with error "
                 << GetLastEGLErrorString();
      return config;
    }

    if (visual_id >= 0) {
      for (int i = 0; i < num_configs; i++) {
        EGLint id;
        if (eglGetConfigAttrib(display, matching_configs[i],
                               EGL_NATIVE_VISUAL_ID, &id) &&
            id == visual_id) {
          config = matching_configs[i];
          break;
        }
      }
    }
    return config;
  }

  LOG(ERROR) << "No suitable EGL configs found.";
  return nullptr;
}

}  // namespace

GLSurface::GLSurface(GLDisplayEGL* display) : display_(display) {
  DCHECK(display_);
}

bool GLSurface::Initialize() {
  return true;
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
  return display_;
}

EGLConfig GLSurface::GetConfig() {
  if (!config_) {
    config_ = ChooseConfig(display_->GetDisplay(), IsSurfaceless(),
                           IsOffscreen(), GetNativeVisualID());
  }
  return config_;
}

EGLint GLSurface::GetNativeVisualID() const {
  return -1;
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

scoped_refptr<GLSurface> InitializeGLSurface(scoped_refptr<GLSurface> surface) {
  if (!surface->Initialize()) {
    return nullptr;
  }
  return surface;
}

}  // namespace gl
