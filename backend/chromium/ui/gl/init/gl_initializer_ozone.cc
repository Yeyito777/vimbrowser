// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/check_op.h"
#include "base/files/file_path.h"
#include "base/logging.h"
#include "base/native_library.h"
#include "base/path_service.h"
#include "base/trace_event/trace_event.h"
#include "ui/gl/gl_bindings.h"
#include "ui/gl/gl_display.h"
#include "ui/gl/gl_display_egl_util.h"
#include "ui/gl/gl_egl_api_implementation.h"
#include "ui/gl/gl_gl_api_implementation.h"
#include "ui/gl/gl_implementation.h"
#include "ui/gl/gl_utils.h"
#include "ui/gl/init/gl_display_initializer.h"
#include "ui/gl/init/gl_initializer.h"
#include "ui/ozone/public/gl_ozone.h"
#include "ui/ozone/public/ozone_platform.h"
#include "ui/ozone/public/surface_factory_ozone.h"

namespace gl {
namespace init {

namespace {

// Loads ANGLE's libEGL and libGLESv2, which are next to the other files of the
// product.
bool LoadANGLELibraries() {
  base::FilePath module_path;
  if (!base::PathService::Get(base::DIR_ASSETS, &module_path)) {
    return false;
  }
  const base::FilePath egl_library_path = module_path.Append("libEGL.so");
  const base::FilePath gles_library_path = module_path.Append("libGLESv2.so");

  base::NativeLibraryLoadError error;
  base::NativeLibrary gles_library;
  {
    TRACE_EVENT("gpu,startup", "Load gles_library");
    gles_library = base::LoadNativeLibrary(gles_library_path, &error);
  }
  if (!gles_library) {
    LOG(ERROR) << "Failed to load GLES library: " << gles_library_path << ": "
               << error.ToString();
    return false;
  }

  base::NativeLibrary egl_library;
  {
    TRACE_EVENT("gpu,startup", "Load egl_library");
    egl_library = base::LoadNativeLibrary(egl_library_path, &error);
  }
  if (!egl_library) {
    LOG(ERROR) << "Failed to load EGL library: " << egl_library_path << ": "
               << error.ToString();
    base::UnloadNativeLibrary(gles_library);
    return false;
  }

  GLGetProcAddressProc get_proc_address =
      reinterpret_cast<GLGetProcAddressProc>(
          base::GetFunctionPointerFromNativeLibrary(egl_library,
                                                    "eglGetProcAddress"));
  if (!get_proc_address) {
    LOG(ERROR) << "eglGetProcAddress not found.";
    base::UnloadNativeLibrary(egl_library);
    base::UnloadNativeLibrary(gles_library);
    return false;
  }

  SetGLGetProcAddressProc(get_proc_address);

  AddGLNativeLibrary(egl_library);
  AddGLNativeLibrary(gles_library);

  return true;
}

}  // namespace

GLDisplayEGL* InitializeGLOneOffPlatform() {
  ui::OzonePlatform* platform = ui::OzonePlatform::GetInstance();
  ui::GLOzone* gl_ozone =
      platform->GetSurfaceFactoryOzone()->GetCurrentGLOzone();
  CHECK(gl_ozone);
  GLDisplayEglUtil::SetInstance(platform->GetGLDisplayEglUtil());
  GLDisplayEGL* display = GetDefaultDisplayEGL();
  if (!InitializeDisplay(display, gl_ozone->GetNativeDisplay())) {
    LOG(ERROR) << "GLDisplayEGL::Initialize failed.";
    return nullptr;
  }
  return display;
}

bool InitializeStaticGLBindings(GLImplementationParts implementation) {
  // Prevent reinitialization with a different implementation.
  DCHECK_EQ(kGLImplementationNone, GetGLImplementation());
  CHECK_EQ(kGLImplementationEGLANGLE, implementation.gl);

  if (!LoadANGLELibraries()) {
    return false;
  }

  SetGLImplementationParts(implementation);
  InitializeStaticGLBindingsGL();
  InitializeStaticGLBindingsEGL();
  return true;
}

}  // namespace init
}  // namespace gl
