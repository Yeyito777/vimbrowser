// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_GL_GL_DISPLAY_H_
#define UI_GL_GL_DISPLAY_H_

#include <EGL/egl.h>
#include <stdint.h>

#include <memory>
#include <vector>

#include "base/no_destructor.h"
#include "build/build_config.h"
#include "ui/gl/gl_export.h"

#if BUILDFLAG(IS_APPLE)
#if __OBJC__
@protocol MTLSharedEvent;
#endif  // __OBJC__
#endif

namespace gl {
struct DisplayExtensionsEGL;

enum DisplayType {
  DEFAULT = 0,
  ANGLE_OPENGL = 5,
  ANGLE_OPENGLES = 6,
  ANGLE_VULKAN = 11,
  ANGLE_SWIFTSHADER = 14,
  ANGLE_OPENGL_EGL = 15,
  ANGLE_OPENGLES_EGL = 16,
  ANGLE_METAL = 17,
};

class GL_EXPORT GLDisplayEGL {
 public:
  GLDisplayEGL(const GLDisplayEGL&) = delete;
  GLDisplayEGL& operator=(const GLDisplayEGL&) = delete;

  ~GLDisplayEGL();

  static GLDisplayEGL* GetDisplayForCurrentContext();

  EGLDisplay GetDisplay() const;
  void Shutdown();

#if BUILDFLAG(IS_MAC)
  // The GPU that ANGLE is asked to use. Has to be set before Initialize().
  void SetSystemDeviceId(uint64_t system_device_id);
#endif

  DisplayType GetDisplayType() const;

  bool IsEGLSurfacelessContextSupported();
  bool IsAndroidNativeFenceSyncSupported();

  bool Initialize(const std::vector<DisplayType>& init_displays,
                  EGLNativeDisplayType native_display);
#if BUILDFLAG(IS_LINUX)
  bool InitializeExtensionSettings();
#endif

  std::unique_ptr<DisplayExtensionsEGL> ext;

#if BUILDFLAG(IS_APPLE)
#if __OBJC__
  bool CreateMetalSharedEvent(id<MTLSharedEvent>* shared_event_out,
                              uint64_t* signal_value_out);
  void WaitForMetalSharedEvent(id<MTLSharedEvent> shared_event,
                               uint64_t signal_value);
#endif  // __OBJC__

  // Call during Initialize/Shutdown to clean initialize/delete the objective C
  // shared event storage
  void InitMetalSharedEventStorage();
  void CleanupMetalSharedEventStorage();
#endif

 private:
  friend class base::NoDestructor<GLDisplayEGL>;

  GLDisplayEGL();

  bool InitializeDisplay(const std::vector<DisplayType>& init_displays,
                         EGLNativeDisplayType native_display);
  void InitializeCommon();

  EGLDisplay display_ = EGL_NO_DISPLAY;
  uint64_t system_device_id_ = 0;
  DisplayType display_type_ = DisplayType::DEFAULT;

  bool egl_surfaceless_context_supported_ = false;
  bool egl_android_native_fence_sync_supported_ = false;

#if BUILDFLAG(IS_APPLE)
  struct ObjCStorage;
  std::unique_ptr<ObjCStorage> objc_storage_;
#endif
};

}  // namespace gl

#endif  // UI_GL_GL_DISPLAY_H_
