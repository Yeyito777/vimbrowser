// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// This file is auto-generated from
// ui/gl/generate_bindings.py
// It's formatted by clang-format using chromium coding style:
//    clang-format -i -style=chromium filename
// DO NOT EDIT!

#ifdef UNSAFE_BUFFERS_BUILD
// TODO(crbug.com/40285824): Remove this and convert code to safer constructs.
#pragma allow_unsafe_buffers
#endif

#include <string>

#include "base/containers/span.h"
#include "base/debug/crash_logging.h"
#include "base/debug/dump_without_crashing.h"
#include "base/trace_event/trace_event.h"
#include "ui/gl/gl_bindings.h"
#include "ui/gl/gl_context.h"
#include "ui/gl/gl_egl_api_implementation.h"
#include "ui/gl/gl_implementation.h"
#include "ui/gl/gl_version_info.h"

namespace gl {

DriverEGL g_driver_egl = {};

void DriverEGL::InitializeStaticBindings(
    GLGetProcAddressProc get_proc_address) {
  TRACE_EVENT("gpu,startup", "DriverEGL::InitializeStaticBindings");
  fn.eglAcquireExternalContextANGLEFn =
      reinterpret_cast<eglAcquireExternalContextANGLEProc>(
          get_proc_address("eglAcquireExternalContextANGLE"));
  fn.eglBindAPIFn =
      reinterpret_cast<eglBindAPIProc>(get_proc_address("eglBindAPI"));
  fn.eglBindTexImageFn = reinterpret_cast<eglBindTexImageProc>(
      get_proc_address("eglBindTexImage"));
  fn.eglChooseConfigFn = reinterpret_cast<eglChooseConfigProc>(
      get_proc_address("eglChooseConfig"));
  fn.eglClientWaitSyncFn = reinterpret_cast<eglClientWaitSyncProc>(
      get_proc_address("eglClientWaitSync"));
  fn.eglClientWaitSyncKHRFn = reinterpret_cast<eglClientWaitSyncKHRProc>(
      get_proc_address("eglClientWaitSyncKHR"));
  fn.eglCopyBuffersFn =
      reinterpret_cast<eglCopyBuffersProc>(get_proc_address("eglCopyBuffers"));
  fn.eglCopyMetalSharedEventANGLEFn =
      reinterpret_cast<eglCopyMetalSharedEventANGLEProc>(
          get_proc_address("eglCopyMetalSharedEventANGLE"));
  fn.eglCreateContextFn = reinterpret_cast<eglCreateContextProc>(
      get_proc_address("eglCreateContext"));
  fn.eglCreateImageFn =
      reinterpret_cast<eglCreateImageProc>(get_proc_address("eglCreateImage"));
  fn.eglCreateImageKHRFn = reinterpret_cast<eglCreateImageKHRProc>(
      get_proc_address("eglCreateImageKHR"));
  fn.eglCreatePbufferFromClientBufferFn =
      reinterpret_cast<eglCreatePbufferFromClientBufferProc>(
          get_proc_address("eglCreatePbufferFromClientBuffer"));
  fn.eglCreatePbufferSurfaceFn = reinterpret_cast<eglCreatePbufferSurfaceProc>(
      get_proc_address("eglCreatePbufferSurface"));
  fn.eglCreatePixmapSurfaceFn = reinterpret_cast<eglCreatePixmapSurfaceProc>(
      get_proc_address("eglCreatePixmapSurface"));
  fn.eglCreatePlatformPixmapSurfaceFn =
      reinterpret_cast<eglCreatePlatformPixmapSurfaceProc>(
          get_proc_address("eglCreatePlatformPixmapSurface"));
  fn.eglCreatePlatformWindowSurfaceFn =
      reinterpret_cast<eglCreatePlatformWindowSurfaceProc>(
          get_proc_address("eglCreatePlatformWindowSurface"));
  fn.eglCreateStreamKHRFn = reinterpret_cast<eglCreateStreamKHRProc>(
      get_proc_address("eglCreateStreamKHR"));
  fn.eglCreateStreamProducerD3DTextureANGLEFn =
      reinterpret_cast<eglCreateStreamProducerD3DTextureANGLEProc>(
          get_proc_address("eglCreateStreamProducerD3DTextureANGLE"));
  fn.eglCreateSyncFn =
      reinterpret_cast<eglCreateSyncProc>(get_proc_address("eglCreateSync"));
  fn.eglCreateSyncKHRFn = reinterpret_cast<eglCreateSyncKHRProc>(
      get_proc_address("eglCreateSyncKHR"));
  fn.eglCreateWindowSurfaceFn = reinterpret_cast<eglCreateWindowSurfaceProc>(
      get_proc_address("eglCreateWindowSurface"));
  fn.eglDebugMessageControlKHRFn =
      reinterpret_cast<eglDebugMessageControlKHRProc>(
          get_proc_address("eglDebugMessageControlKHR"));
  fn.eglDestroyContextFn = reinterpret_cast<eglDestroyContextProc>(
      get_proc_address("eglDestroyContext"));
  fn.eglDestroyImageFn = reinterpret_cast<eglDestroyImageProc>(
      get_proc_address("eglDestroyImage"));
  fn.eglDestroyImageKHRFn = reinterpret_cast<eglDestroyImageKHRProc>(
      get_proc_address("eglDestroyImageKHR"));
  fn.eglDestroyStreamKHRFn = reinterpret_cast<eglDestroyStreamKHRProc>(
      get_proc_address("eglDestroyStreamKHR"));
  fn.eglDestroySurfaceFn = reinterpret_cast<eglDestroySurfaceProc>(
      get_proc_address("eglDestroySurface"));
  fn.eglDestroySyncFn =
      reinterpret_cast<eglDestroySyncProc>(get_proc_address("eglDestroySync"));
  fn.eglDestroySyncKHRFn = reinterpret_cast<eglDestroySyncKHRProc>(
      get_proc_address("eglDestroySyncKHR"));
  fn.eglDupNativeFenceFDANDROIDFn =
      reinterpret_cast<eglDupNativeFenceFDANDROIDProc>(
          get_proc_address("eglDupNativeFenceFDANDROID"));
  fn.eglExportDMABUFImageMESAFn =
      reinterpret_cast<eglExportDMABUFImageMESAProc>(
          get_proc_address("eglExportDMABUFImageMESA"));
  fn.eglExportDMABUFImageQueryMESAFn =
      reinterpret_cast<eglExportDMABUFImageQueryMESAProc>(
          get_proc_address("eglExportDMABUFImageQueryMESA"));
  fn.eglExportVkImageANGLEFn = reinterpret_cast<eglExportVkImageANGLEProc>(
      get_proc_address("eglExportVkImageANGLE"));
  fn.eglGetCompositorTimingANDROIDFn =
      reinterpret_cast<eglGetCompositorTimingANDROIDProc>(
          get_proc_address("eglGetCompositorTimingANDROID"));
  fn.eglGetCompositorTimingSupportedANDROIDFn =
      reinterpret_cast<eglGetCompositorTimingSupportedANDROIDProc>(
          get_proc_address("eglGetCompositorTimingSupportedANDROID"));
  fn.eglGetConfigAttribFn = reinterpret_cast<eglGetConfigAttribProc>(
      get_proc_address("eglGetConfigAttrib"));
  fn.eglGetConfigsFn =
      reinterpret_cast<eglGetConfigsProc>(get_proc_address("eglGetConfigs"));
  fn.eglGetCurrentContextFn = reinterpret_cast<eglGetCurrentContextProc>(
      get_proc_address("eglGetCurrentContext"));
  fn.eglGetCurrentDisplayFn = reinterpret_cast<eglGetCurrentDisplayProc>(
      get_proc_address("eglGetCurrentDisplay"));
  fn.eglGetCurrentSurfaceFn = reinterpret_cast<eglGetCurrentSurfaceProc>(
      get_proc_address("eglGetCurrentSurface"));
  fn.eglGetDisplayFn =
      reinterpret_cast<eglGetDisplayProc>(get_proc_address("eglGetDisplay"));
  fn.eglGetErrorFn =
      reinterpret_cast<eglGetErrorProc>(get_proc_address("eglGetError"));
  fn.eglGetFrameTimestampsANDROIDFn =
      reinterpret_cast<eglGetFrameTimestampsANDROIDProc>(
          get_proc_address("eglGetFrameTimestampsANDROID"));
  fn.eglGetFrameTimestampSupportedANDROIDFn =
      reinterpret_cast<eglGetFrameTimestampSupportedANDROIDProc>(
          get_proc_address("eglGetFrameTimestampSupportedANDROID"));
  fn.eglGetMscRateANGLEFn = reinterpret_cast<eglGetMscRateANGLEProc>(
      get_proc_address("eglGetMscRateANGLE"));
  fn.eglGetNativeClientBufferANDROIDFn =
      reinterpret_cast<eglGetNativeClientBufferANDROIDProc>(
          get_proc_address("eglGetNativeClientBufferANDROID"));
  fn.eglGetNextFrameIdANDROIDFn =
      reinterpret_cast<eglGetNextFrameIdANDROIDProc>(
          get_proc_address("eglGetNextFrameIdANDROID"));
  fn.eglGetPlatformDisplayFn = reinterpret_cast<eglGetPlatformDisplayProc>(
      get_proc_address("eglGetPlatformDisplay"));
  fn.eglGetProcAddressFn = reinterpret_cast<eglGetProcAddressProc>(
      get_proc_address("eglGetProcAddress"));
  fn.eglGetSyncAttribFn = reinterpret_cast<eglGetSyncAttribProc>(
      get_proc_address("eglGetSyncAttrib"));
  fn.eglGetSyncAttribKHRFn = reinterpret_cast<eglGetSyncAttribKHRProc>(
      get_proc_address("eglGetSyncAttribKHR"));
  fn.eglGetSyncValuesCHROMIUMFn =
      reinterpret_cast<eglGetSyncValuesCHROMIUMProc>(
          get_proc_address("eglGetSyncValuesCHROMIUM"));
  fn.eglHandleGPUSwitchANGLEFn = reinterpret_cast<eglHandleGPUSwitchANGLEProc>(
      get_proc_address("eglHandleGPUSwitchANGLE"));
  fn.eglImageFlushExternalEXTFn =
      reinterpret_cast<eglImageFlushExternalEXTProc>(
          get_proc_address("eglImageFlushExternalEXT"));
  fn.eglInitializeFn =
      reinterpret_cast<eglInitializeProc>(get_proc_address("eglInitialize"));
  fn.eglLabelObjectKHRFn = reinterpret_cast<eglLabelObjectKHRProc>(
      get_proc_address("eglLabelObjectKHR"));
  fn.eglLockVulkanQueueANGLEFn = reinterpret_cast<eglLockVulkanQueueANGLEProc>(
      get_proc_address("eglLockVulkanQueueANGLE"));
  fn.eglMakeCurrentFn =
      reinterpret_cast<eglMakeCurrentProc>(get_proc_address("eglMakeCurrent"));
  fn.eglPostSubBufferNVFn = reinterpret_cast<eglPostSubBufferNVProc>(
      get_proc_address("eglPostSubBufferNV"));
  fn.eglPresentationTimeANDROIDFn =
      reinterpret_cast<eglPresentationTimeANDROIDProc>(
          get_proc_address("eglPresentationTimeANDROID"));
  fn.eglQueryAPIFn =
      reinterpret_cast<eglQueryAPIProc>(get_proc_address("eglQueryAPI"));
  fn.eglQueryContextFn = reinterpret_cast<eglQueryContextProc>(
      get_proc_address("eglQueryContext"));
  fn.eglQueryDebugKHRFn = reinterpret_cast<eglQueryDebugKHRProc>(
      get_proc_address("eglQueryDebugKHR"));
  fn.eglQueryDeviceAttribEXTFn = reinterpret_cast<eglQueryDeviceAttribEXTProc>(
      get_proc_address("eglQueryDeviceAttribEXT"));
  fn.eglQueryDevicesEXTFn = reinterpret_cast<eglQueryDevicesEXTProc>(
      get_proc_address("eglQueryDevicesEXT"));
  fn.eglQueryDeviceStringEXTFn = reinterpret_cast<eglQueryDeviceStringEXTProc>(
      get_proc_address("eglQueryDeviceStringEXT"));
  fn.eglQueryDisplayAttribANGLEFn =
      reinterpret_cast<eglQueryDisplayAttribANGLEProc>(
          get_proc_address("eglQueryDisplayAttribANGLE"));
  fn.eglQueryDisplayAttribEXTFn =
      reinterpret_cast<eglQueryDisplayAttribEXTProc>(
          get_proc_address("eglQueryDisplayAttribEXT"));
  fn.eglQueryDmaBufFormatsEXTFn =
      reinterpret_cast<eglQueryDmaBufFormatsEXTProc>(
          get_proc_address("eglQueryDmaBufFormatsEXT"));
  fn.eglQueryDmaBufModifiersEXTFn =
      reinterpret_cast<eglQueryDmaBufModifiersEXTProc>(
          get_proc_address("eglQueryDmaBufModifiersEXT"));
  fn.eglQueryStreamKHRFn = reinterpret_cast<eglQueryStreamKHRProc>(
      get_proc_address("eglQueryStreamKHR"));
  fn.eglQueryStreamu64KHRFn = reinterpret_cast<eglQueryStreamu64KHRProc>(
      get_proc_address("eglQueryStreamu64KHR"));
  fn.eglQueryStringFn =
      reinterpret_cast<eglQueryStringProc>(get_proc_address("eglQueryString"));
  fn.eglQueryStringiANGLEFn = reinterpret_cast<eglQueryStringiANGLEProc>(
      get_proc_address("eglQueryStringiANGLE"));
  fn.eglQuerySurfaceFn = reinterpret_cast<eglQuerySurfaceProc>(
      get_proc_address("eglQuerySurface"));
  fn.eglQuerySurfacePointerANGLEFn =
      reinterpret_cast<eglQuerySurfacePointerANGLEProc>(
          get_proc_address("eglQuerySurfacePointerANGLE"));
  fn.eglReacquireHighPowerGPUANGLEFn =
      reinterpret_cast<eglReacquireHighPowerGPUANGLEProc>(
          get_proc_address("eglReacquireHighPowerGPUANGLE"));
  fn.eglReleaseExternalContextANGLEFn =
      reinterpret_cast<eglReleaseExternalContextANGLEProc>(
          get_proc_address("eglReleaseExternalContextANGLE"));
  fn.eglReleaseHighPowerGPUANGLEFn =
      reinterpret_cast<eglReleaseHighPowerGPUANGLEProc>(
          get_proc_address("eglReleaseHighPowerGPUANGLE"));
  fn.eglReleaseTexImageFn = reinterpret_cast<eglReleaseTexImageProc>(
      get_proc_address("eglReleaseTexImage"));
  fn.eglReleaseThreadFn = reinterpret_cast<eglReleaseThreadProc>(
      get_proc_address("eglReleaseThread"));
  fn.eglSetBlobCacheFuncsANDROIDFn =
      reinterpret_cast<eglSetBlobCacheFuncsANDROIDProc>(
          get_proc_address("eglSetBlobCacheFuncsANDROID"));
  fn.eglSetValidationEnabledANGLEFn =
      reinterpret_cast<eglSetValidationEnabledANGLEProc>(
          get_proc_address("eglSetValidationEnabledANGLE"));
  fn.eglStreamAttribKHRFn = reinterpret_cast<eglStreamAttribKHRProc>(
      get_proc_address("eglStreamAttribKHR"));
  fn.eglStreamConsumerAcquireKHRFn =
      reinterpret_cast<eglStreamConsumerAcquireKHRProc>(
          get_proc_address("eglStreamConsumerAcquireKHR"));
  fn.eglStreamConsumerGLTextureExternalAttribsNVFn =
      reinterpret_cast<eglStreamConsumerGLTextureExternalAttribsNVProc>(
          get_proc_address("eglStreamConsumerGLTextureExternalAttribsNV"));
  fn.eglStreamConsumerGLTextureExternalKHRFn =
      reinterpret_cast<eglStreamConsumerGLTextureExternalKHRProc>(
          get_proc_address("eglStreamConsumerGLTextureExternalKHR"));
  fn.eglStreamConsumerReleaseKHRFn =
      reinterpret_cast<eglStreamConsumerReleaseKHRProc>(
          get_proc_address("eglStreamConsumerReleaseKHR"));
  fn.eglStreamPostD3DTextureANGLEFn =
      reinterpret_cast<eglStreamPostD3DTextureANGLEProc>(
          get_proc_address("eglStreamPostD3DTextureANGLE"));
  fn.eglSurfaceAttribFn = reinterpret_cast<eglSurfaceAttribProc>(
      get_proc_address("eglSurfaceAttrib"));
  fn.eglSwapBuffersFn =
      reinterpret_cast<eglSwapBuffersProc>(get_proc_address("eglSwapBuffers"));
  fn.eglSwapBuffersWithDamageKHRFn =
      reinterpret_cast<eglSwapBuffersWithDamageKHRProc>(
          get_proc_address("eglSwapBuffersWithDamageKHR"));
  fn.eglSwapIntervalFn = reinterpret_cast<eglSwapIntervalProc>(
      get_proc_address("eglSwapInterval"));
  fn.eglTerminateFn =
      reinterpret_cast<eglTerminateProc>(get_proc_address("eglTerminate"));
  fn.eglUnlockVulkanQueueANGLEFn =
      reinterpret_cast<eglUnlockVulkanQueueANGLEProc>(
          get_proc_address("eglUnlockVulkanQueueANGLE"));
  fn.eglWaitClientFn =
      reinterpret_cast<eglWaitClientProc>(get_proc_address("eglWaitClient"));
  fn.eglWaitGLFn =
      reinterpret_cast<eglWaitGLProc>(get_proc_address("eglWaitGL"));
  fn.eglWaitNativeFn =
      reinterpret_cast<eglWaitNativeProc>(get_proc_address("eglWaitNative"));
  fn.eglWaitSyncFn =
      reinterpret_cast<eglWaitSyncProc>(get_proc_address("eglWaitSync"));
  fn.eglWaitSyncKHRFn =
      reinterpret_cast<eglWaitSyncKHRProc>(get_proc_address("eglWaitSyncKHR"));
  fn.eglWaitUntilWorkScheduledANGLEFn =
      reinterpret_cast<eglWaitUntilWorkScheduledANGLEProc>(
          get_proc_address("eglWaitUntilWorkScheduledANGLE"));
}

void ClientExtensionsEGL::InitializeClientExtensionSettings() {
  TRACE_EVENT("gpu,startup", "DriverEGL::InitializeClientExtensionSettings");
  std::string client_extensions(GetClientExtensions());
  [[maybe_unused]] gfx::ExtensionSet extensions(
      gfx::MakeExtensionSet(client_extensions));

  b_EGL_ANGLE_display_power_preference =
      gfx::HasExtension(extensions, "EGL_ANGLE_display_power_preference");
  b_EGL_ANGLE_feature_control =
      gfx::HasExtension(extensions, "EGL_ANGLE_feature_control");
  b_EGL_ANGLE_no_error = gfx::HasExtension(extensions, "EGL_ANGLE_no_error");
  b_EGL_ANGLE_platform_angle =
      gfx::HasExtension(extensions, "EGL_ANGLE_platform_angle");
  b_EGL_ANGLE_platform_angle_d3d =
      gfx::HasExtension(extensions, "EGL_ANGLE_platform_angle_d3d");
  b_EGL_ANGLE_platform_angle_device_id =
      gfx::HasExtension(extensions, "EGL_ANGLE_platform_angle_device_id");
  b_EGL_ANGLE_platform_angle_device_type_egl_angle = gfx::HasExtension(
      extensions, "EGL_ANGLE_platform_angle_device_type_egl_angle");
  b_EGL_ANGLE_platform_angle_device_type_swiftshader = gfx::HasExtension(
      extensions, "EGL_ANGLE_platform_angle_device_type_swiftshader");
  b_EGL_ANGLE_platform_angle_metal =
      gfx::HasExtension(extensions, "EGL_ANGLE_platform_angle_metal");
  b_EGL_ANGLE_platform_angle_null =
      gfx::HasExtension(extensions, "EGL_ANGLE_platform_angle_null");
  b_EGL_ANGLE_platform_angle_opengl =
      gfx::HasExtension(extensions, "EGL_ANGLE_platform_angle_opengl");
  b_EGL_ANGLE_platform_angle_vulkan =
      gfx::HasExtension(extensions, "EGL_ANGLE_platform_angle_vulkan");
  b_EGL_EXT_device_base = gfx::HasExtension(extensions, "EGL_EXT_device_base");
  b_EGL_EXT_device_enumeration =
      gfx::HasExtension(extensions, "EGL_EXT_device_enumeration");
  b_EGL_EXT_device_query =
      gfx::HasExtension(extensions, "EGL_EXT_device_query");
  b_EGL_EXT_platform_base =
      gfx::HasExtension(extensions, "EGL_EXT_platform_base");
  b_EGL_EXT_platform_device =
      gfx::HasExtension(extensions, "EGL_EXT_platform_device");
  b_EGL_KHR_debug = gfx::HasExtension(extensions, "EGL_KHR_debug");
  b_EGL_KHR_platform_gbm =
      gfx::HasExtension(extensions, "EGL_KHR_platform_gbm");
  b_EGL_MESA_platform_surfaceless =
      gfx::HasExtension(extensions, "EGL_MESA_platform_surfaceless");
}

void DisplayExtensionsEGL::InitializeExtensionSettings(EGLDisplay display) {
  TRACE_EVENT("gpu,startup", "DriverEGL::InitializeExtensionSettings");
  std::string platform_extensions(GetPlatformExtensions(display));
  [[maybe_unused]] gfx::ExtensionSet extensions(
      gfx::MakeExtensionSet(platform_extensions));

  b_EGL_ANDROID_blob_cache =
      gfx::HasExtension(extensions, "EGL_ANDROID_blob_cache");
  b_EGL_ANDROID_create_native_client_buffer =
      gfx::HasExtension(extensions, "EGL_ANDROID_create_native_client_buffer");
  b_EGL_ANDROID_front_buffer_auto_refresh =
      gfx::HasExtension(extensions, "EGL_ANDROID_front_buffer_auto_refresh");
  b_EGL_ANDROID_get_frame_timestamps =
      gfx::HasExtension(extensions, "EGL_ANDROID_get_frame_timestamps");
  b_EGL_ANDROID_get_native_client_buffer =
      gfx::HasExtension(extensions, "EGL_ANDROID_get_native_client_buffer");
  b_EGL_ANDROID_native_fence_sync =
      gfx::HasExtension(extensions, "EGL_ANDROID_native_fence_sync");
  b_EGL_ANDROID_presentation_time =
      gfx::HasExtension(extensions, "EGL_ANDROID_presentation_time");
  b_EGL_ANGLE_context_virtualization =
      gfx::HasExtension(extensions, "EGL_ANGLE_context_virtualization");
  b_EGL_ANGLE_create_context_backwards_compatible = gfx::HasExtension(
      extensions, "EGL_ANGLE_create_context_backwards_compatible");
  b_EGL_ANGLE_create_context_client_arrays =
      gfx::HasExtension(extensions, "EGL_ANGLE_create_context_client_arrays");
  b_EGL_ANGLE_create_context_passthrough_shaders = gfx::HasExtension(
      extensions, "EGL_ANGLE_create_context_passthrough_shaders");
  b_EGL_ANGLE_create_context_webgl_compatibility = gfx::HasExtension(
      extensions, "EGL_ANGLE_create_context_webgl_compatibility");
  b_EGL_ANGLE_d3d_share_handle_client_buffer =
      gfx::HasExtension(extensions, "EGL_ANGLE_d3d_share_handle_client_buffer");
  b_EGL_ANGLE_device_vulkan =
      gfx::HasExtension(extensions, "EGL_ANGLE_device_vulkan");
  b_EGL_ANGLE_display_semaphore_share_group =
      gfx::HasExtension(extensions, "EGL_ANGLE_display_semaphore_share_group");
  b_EGL_ANGLE_display_texture_share_group =
      gfx::HasExtension(extensions, "EGL_ANGLE_display_texture_share_group");
  b_EGL_ANGLE_external_context_and_surface =
      gfx::HasExtension(extensions, "EGL_ANGLE_external_context_and_surface");
  b_EGL_ANGLE_global_fence_sync =
      gfx::HasExtension(extensions, "EGL_ANGLE_global_fence_sync");
  b_EGL_ANGLE_iosurface_client_buffer =
      gfx::HasExtension(extensions, "EGL_ANGLE_iosurface_client_buffer");
  b_EGL_ANGLE_keyed_mutex =
      gfx::HasExtension(extensions, "EGL_ANGLE_keyed_mutex");
  b_EGL_ANGLE_metal_shared_event_sync =
      gfx::HasExtension(extensions, "EGL_ANGLE_metal_shared_event_sync");
  b_EGL_ANGLE_no_error = gfx::HasExtension(extensions, "EGL_ANGLE_no_error");
  b_EGL_ANGLE_power_preference =
      gfx::HasExtension(extensions, "EGL_ANGLE_power_preference");
  b_EGL_ANGLE_query_surface_pointer =
      gfx::HasExtension(extensions, "EGL_ANGLE_query_surface_pointer");
  b_EGL_ANGLE_robust_resource_initialization =
      gfx::HasExtension(extensions, "EGL_ANGLE_robust_resource_initialization");
  b_EGL_ANGLE_stream_producer_d3d_texture =
      gfx::HasExtension(extensions, "EGL_ANGLE_stream_producer_d3d_texture");
  b_EGL_ANGLE_surface_d3d_texture_2d_share_handle = gfx::HasExtension(
      extensions, "EGL_ANGLE_surface_d3d_texture_2d_share_handle");
  b_EGL_ANGLE_surface_orientation =
      gfx::HasExtension(extensions, "EGL_ANGLE_surface_orientation");
  b_EGL_ANGLE_sync_control_rate =
      gfx::HasExtension(extensions, "EGL_ANGLE_sync_control_rate");
  b_EGL_ANGLE_vulkan_image =
      gfx::HasExtension(extensions, "EGL_ANGLE_vulkan_image");
  b_EGL_ANGLE_wait_until_work_scheduled =
      gfx::HasExtension(extensions, "EGL_ANGLE_wait_until_work_scheduled");
  b_EGL_ANGLE_window_fixed_size =
      gfx::HasExtension(extensions, "EGL_ANGLE_window_fixed_size");
  b_EGL_ARM_implicit_external_sync =
      gfx::HasExtension(extensions, "EGL_ARM_implicit_external_sync");
  b_EGL_CHROMIUM_create_context_bind_generates_resource = gfx::HasExtension(
      extensions, "EGL_CHROMIUM_create_context_bind_generates_resource");
  b_EGL_CHROMIUM_sync_control =
      gfx::HasExtension(extensions, "EGL_CHROMIUM_sync_control");
  b_EGL_EXT_create_context_robustness =
      gfx::HasExtension(extensions, "EGL_EXT_create_context_robustness");
  b_EGL_EXT_gl_colorspace_display_p3 =
      gfx::HasExtension(extensions, "EGL_EXT_gl_colorspace_display_p3");
  b_EGL_EXT_gl_colorspace_display_p3_passthrough = gfx::HasExtension(
      extensions, "EGL_EXT_gl_colorspace_display_p3_passthrough");
  b_EGL_EXT_image_dma_buf_import =
      gfx::HasExtension(extensions, "EGL_EXT_image_dma_buf_import");
  b_EGL_EXT_image_dma_buf_import_modifiers =
      gfx::HasExtension(extensions, "EGL_EXT_image_dma_buf_import_modifiers");
  b_EGL_EXT_image_flush_external =
      gfx::HasExtension(extensions, "EGL_EXT_image_flush_external");
  b_EGL_EXT_pixel_format_float =
      gfx::HasExtension(extensions, "EGL_EXT_pixel_format_float");
  b_EGL_IMG_context_priority =
      gfx::HasExtension(extensions, "EGL_IMG_context_priority");
  b_EGL_KHR_create_context =
      gfx::HasExtension(extensions, "EGL_KHR_create_context");
  b_EGL_KHR_fence_sync = gfx::HasExtension(extensions, "EGL_KHR_fence_sync");
  b_EGL_KHR_gl_colorspace =
      gfx::HasExtension(extensions, "EGL_KHR_gl_colorspace");
  b_EGL_KHR_gl_texture_2D_image =
      gfx::HasExtension(extensions, "EGL_KHR_gl_texture_2D_image");
  b_EGL_KHR_image = gfx::HasExtension(extensions, "EGL_KHR_image");
  b_EGL_KHR_image_base = gfx::HasExtension(extensions, "EGL_KHR_image_base");
  b_EGL_KHR_no_config_context =
      gfx::HasExtension(extensions, "EGL_KHR_no_config_context");
  b_EGL_KHR_stream = gfx::HasExtension(extensions, "EGL_KHR_stream");
  b_EGL_KHR_stream_consumer_gltexture =
      gfx::HasExtension(extensions, "EGL_KHR_stream_consumer_gltexture");
  b_EGL_KHR_surfaceless_context =
      gfx::HasExtension(extensions, "EGL_KHR_surfaceless_context");
  b_EGL_KHR_swap_buffers_with_damage =
      gfx::HasExtension(extensions, "EGL_KHR_swap_buffers_with_damage");
  b_EGL_KHR_wait_sync = gfx::HasExtension(extensions, "EGL_KHR_wait_sync");
  b_EGL_MESA_image_dma_buf_export =
      gfx::HasExtension(extensions, "EGL_MESA_image_dma_buf_export");
  b_EGL_NOK_texture_from_pixmap =
      gfx::HasExtension(extensions, "EGL_NOK_texture_from_pixmap");
  b_EGL_NV_post_sub_buffer =
      gfx::HasExtension(extensions, "EGL_NV_post_sub_buffer");
  b_EGL_NV_robustness_video_memory_purge =
      gfx::HasExtension(extensions, "EGL_NV_robustness_video_memory_purge");
  b_EGL_NV_stream_consumer_gltexture_yuv =
      gfx::HasExtension(extensions, "EGL_NV_stream_consumer_gltexture_yuv");
  b_GL_CHROMIUM_egl_android_native_fence_sync_hack = gfx::HasExtension(
      extensions, "GL_CHROMIUM_egl_android_native_fence_sync_hack");
  b_GL_CHROMIUM_egl_khr_fence_sync_hack =
      gfx::HasExtension(extensions, "GL_CHROMIUM_egl_khr_fence_sync_hack");
}

void DriverEGL::ClearBindings() {
  *this = {};
}

void EGLApiBase::eglAcquireExternalContextANGLEFn(EGLDisplay dpy,
                                                  EGLSurface readAndDraw) {
  driver_->fn.eglAcquireExternalContextANGLEFn(dpy, readAndDraw);
}

EGLBoolean EGLApiBase::eglBindAPIFn(EGLenum api) {
  return driver_->fn.eglBindAPIFn(api);
}

EGLBoolean EGLApiBase::eglBindTexImageFn(EGLDisplay dpy,
                                         EGLSurface surface,
                                         EGLint buffer) {
  return driver_->fn.eglBindTexImageFn(dpy, surface, buffer);
}

EGLBoolean EGLApiBase::eglChooseConfigFn(EGLDisplay dpy,
                                         const EGLint* attrib_list,
                                         EGLConfig* configs,
                                         EGLint config_size,
                                         EGLint* num_config) {
  return driver_->fn.eglChooseConfigFn(dpy, attrib_list, configs, config_size,
                                       num_config);
}

EGLint EGLApiBase::eglClientWaitSyncFn(EGLDisplay dpy,
                                       EGLSync sync,
                                       EGLint flags,
                                       EGLTime timeout) {
  return driver_->fn.eglClientWaitSyncFn(dpy, sync, flags, timeout);
}

EGLint EGLApiBase::eglClientWaitSyncKHRFn(EGLDisplay dpy,
                                          EGLSyncKHR sync,
                                          EGLint flags,
                                          EGLTimeKHR timeout) {
  return driver_->fn.eglClientWaitSyncKHRFn(dpy, sync, flags, timeout);
}

EGLBoolean EGLApiBase::eglCopyBuffersFn(EGLDisplay dpy,
                                        EGLSurface surface,
                                        EGLNativePixmapType target) {
  return driver_->fn.eglCopyBuffersFn(dpy, surface, target);
}

void* EGLApiBase::eglCopyMetalSharedEventANGLEFn(EGLDisplay dpy, EGLSync sync) {
  return driver_->fn.eglCopyMetalSharedEventANGLEFn(dpy, sync);
}

EGLContext EGLApiBase::eglCreateContextFn(EGLDisplay dpy,
                                          EGLConfig config,
                                          EGLContext share_context,
                                          const EGLint* attrib_list) {
  return driver_->fn.eglCreateContextFn(dpy, config, share_context,
                                        attrib_list);
}

EGLImage EGLApiBase::eglCreateImageFn(EGLDisplay dpy,
                                      EGLContext ctx,
                                      EGLenum target,
                                      EGLClientBuffer buffer,
                                      const EGLAttrib* attrib_list) {
  return driver_->fn.eglCreateImageFn(dpy, ctx, target, buffer, attrib_list);
}

EGLImageKHR EGLApiBase::eglCreateImageKHRFn(EGLDisplay dpy,
                                            EGLContext ctx,
                                            EGLenum target,
                                            EGLClientBuffer buffer,
                                            const EGLint* attrib_list) {
  return driver_->fn.eglCreateImageKHRFn(dpy, ctx, target, buffer, attrib_list);
}

EGLSurface EGLApiBase::eglCreatePbufferFromClientBufferFn(
    EGLDisplay dpy,
    EGLenum buftype,
    void* buffer,
    EGLConfig config,
    const EGLint* attrib_list) {
  return driver_->fn.eglCreatePbufferFromClientBufferFn(dpy, buftype, buffer,
                                                        config, attrib_list);
}

EGLSurface EGLApiBase::eglCreatePbufferSurfaceFn(EGLDisplay dpy,
                                                 EGLConfig config,
                                                 const EGLint* attrib_list) {
  return driver_->fn.eglCreatePbufferSurfaceFn(dpy, config, attrib_list);
}

EGLSurface EGLApiBase::eglCreatePixmapSurfaceFn(EGLDisplay dpy,
                                                EGLConfig config,
                                                EGLNativePixmapType pixmap,
                                                const EGLint* attrib_list) {
  return driver_->fn.eglCreatePixmapSurfaceFn(dpy, config, pixmap, attrib_list);
}

EGLSurface EGLApiBase::eglCreatePlatformPixmapSurfaceFn(
    EGLDisplay dpy,
    EGLConfig config,
    void* native_pixmap,
    const EGLAttrib* attrib_list) {
  return driver_->fn.eglCreatePlatformPixmapSurfaceFn(
      dpy, config, native_pixmap, attrib_list);
}

EGLSurface EGLApiBase::eglCreatePlatformWindowSurfaceFn(
    EGLDisplay dpy,
    EGLConfig config,
    void* native_window,
    const EGLAttrib* attrib_list) {
  return driver_->fn.eglCreatePlatformWindowSurfaceFn(
      dpy, config, native_window, attrib_list);
}

EGLStreamKHR EGLApiBase::eglCreateStreamKHRFn(EGLDisplay dpy,
                                              const EGLint* attrib_list) {
  return driver_->fn.eglCreateStreamKHRFn(dpy, attrib_list);
}

EGLBoolean EGLApiBase::eglCreateStreamProducerD3DTextureANGLEFn(
    EGLDisplay dpy,
    EGLStreamKHR stream,
    EGLAttrib* attrib_list) {
  return driver_->fn.eglCreateStreamProducerD3DTextureANGLEFn(dpy, stream,
                                                              attrib_list);
}

EGLSync EGLApiBase::eglCreateSyncFn(EGLDisplay dpy,
                                    EGLenum type,
                                    const EGLAttrib* attrib_list) {
  return driver_->fn.eglCreateSyncFn(dpy, type, attrib_list);
}

EGLSyncKHR EGLApiBase::eglCreateSyncKHRFn(EGLDisplay dpy,
                                          EGLenum type,
                                          const EGLint* attrib_list) {
  return driver_->fn.eglCreateSyncKHRFn(dpy, type, attrib_list);
}

EGLSurface EGLApiBase::eglCreateWindowSurfaceFn(EGLDisplay dpy,
                                                EGLConfig config,
                                                EGLNativeWindowType win,
                                                const EGLint* attrib_list) {
  return driver_->fn.eglCreateWindowSurfaceFn(dpy, config, win, attrib_list);
}

EGLint EGLApiBase::eglDebugMessageControlKHRFn(EGLDEBUGPROCKHR callback,
                                               const EGLAttrib* attrib_list) {
  return driver_->fn.eglDebugMessageControlKHRFn(callback, attrib_list);
}

EGLBoolean EGLApiBase::eglDestroyContextFn(EGLDisplay dpy, EGLContext ctx) {
  return driver_->fn.eglDestroyContextFn(dpy, ctx);
}

EGLBoolean EGLApiBase::eglDestroyImageFn(EGLDisplay dpy, EGLImage image) {
  return driver_->fn.eglDestroyImageFn(dpy, image);
}

EGLBoolean EGLApiBase::eglDestroyImageKHRFn(EGLDisplay dpy, EGLImageKHR image) {
  return driver_->fn.eglDestroyImageKHRFn(dpy, image);
}

EGLBoolean EGLApiBase::eglDestroyStreamKHRFn(EGLDisplay dpy,
                                             EGLStreamKHR stream) {
  return driver_->fn.eglDestroyStreamKHRFn(dpy, stream);
}

EGLBoolean EGLApiBase::eglDestroySurfaceFn(EGLDisplay dpy, EGLSurface surface) {
  return driver_->fn.eglDestroySurfaceFn(dpy, surface);
}

EGLBoolean EGLApiBase::eglDestroySyncFn(EGLDisplay dpy, EGLSync sync) {
  return driver_->fn.eglDestroySyncFn(dpy, sync);
}

EGLBoolean EGLApiBase::eglDestroySyncKHRFn(EGLDisplay dpy, EGLSyncKHR sync) {
  return driver_->fn.eglDestroySyncKHRFn(dpy, sync);
}

EGLint EGLApiBase::eglDupNativeFenceFDANDROIDFn(EGLDisplay dpy,
                                                EGLSyncKHR sync) {
  return driver_->fn.eglDupNativeFenceFDANDROIDFn(dpy, sync);
}

EGLBoolean EGLApiBase::eglExportDMABUFImageMESAFn(EGLDisplay dpy,
                                                  EGLImageKHR image,
                                                  int* fds,
                                                  EGLint* strides,
                                                  EGLint* offsets) {
  return driver_->fn.eglExportDMABUFImageMESAFn(dpy, image, fds, strides,
                                                offsets);
}

EGLBoolean EGLApiBase::eglExportDMABUFImageQueryMESAFn(
    EGLDisplay dpy,
    EGLImageKHR image,
    int* fourcc,
    int* num_planes,
    EGLuint64KHR* modifiers) {
  return driver_->fn.eglExportDMABUFImageQueryMESAFn(dpy, image, fourcc,
                                                     num_planes, modifiers);
}

EGLBoolean EGLApiBase::eglExportVkImageANGLEFn(EGLDisplay dpy,
                                               EGLImageKHR image,
                                               void* vk_image,
                                               void* vk_image_create_info) {
  return driver_->fn.eglExportVkImageANGLEFn(dpy, image, vk_image,
                                             vk_image_create_info);
}

EGLBoolean EGLApiBase::eglGetCompositorTimingANDROIDFn(
    EGLDisplay dpy,
    EGLSurface surface,
    EGLint numTimestamps,
    EGLint* names,
    EGLnsecsANDROID* values) {
  return driver_->fn.eglGetCompositorTimingANDROIDFn(
      dpy, surface, numTimestamps, names, values);
}

EGLBoolean EGLApiBase::eglGetCompositorTimingSupportedANDROIDFn(
    EGLDisplay dpy,
    EGLSurface surface,
    EGLint timestamp) {
  return driver_->fn.eglGetCompositorTimingSupportedANDROIDFn(dpy, surface,
                                                              timestamp);
}

EGLBoolean EGLApiBase::eglGetConfigAttribFn(EGLDisplay dpy,
                                            EGLConfig config,
                                            EGLint attribute,
                                            EGLint* value) {
  return driver_->fn.eglGetConfigAttribFn(dpy, config, attribute, value);
}

EGLBoolean EGLApiBase::eglGetConfigsFn(EGLDisplay dpy,
                                       EGLConfig* configs,
                                       EGLint config_size,
                                       EGLint* num_config) {
  return driver_->fn.eglGetConfigsFn(dpy, configs, config_size, num_config);
}

EGLContext EGLApiBase::eglGetCurrentContextFn(void) {
  return driver_->fn.eglGetCurrentContextFn();
}

EGLDisplay EGLApiBase::eglGetCurrentDisplayFn(void) {
  return driver_->fn.eglGetCurrentDisplayFn();
}

EGLSurface EGLApiBase::eglGetCurrentSurfaceFn(EGLint readdraw) {
  return driver_->fn.eglGetCurrentSurfaceFn(readdraw);
}

EGLDisplay EGLApiBase::eglGetDisplayFn(EGLNativeDisplayType display_id) {
  return driver_->fn.eglGetDisplayFn(display_id);
}

EGLint EGLApiBase::eglGetErrorFn(void) {
  return driver_->fn.eglGetErrorFn();
}

EGLBoolean EGLApiBase::eglGetFrameTimestampsANDROIDFn(EGLDisplay dpy,
                                                      EGLSurface surface,
                                                      EGLuint64KHR frameId,
                                                      EGLint numTimestamps,
                                                      EGLint* timestamps,
                                                      EGLnsecsANDROID* values) {
  return driver_->fn.eglGetFrameTimestampsANDROIDFn(
      dpy, surface, frameId, numTimestamps, timestamps, values);
}

EGLBoolean EGLApiBase::eglGetFrameTimestampSupportedANDROIDFn(
    EGLDisplay dpy,
    EGLSurface surface,
    EGLint timestamp) {
  return driver_->fn.eglGetFrameTimestampSupportedANDROIDFn(dpy, surface,
                                                            timestamp);
}

EGLBoolean EGLApiBase::eglGetMscRateANGLEFn(EGLDisplay dpy,
                                            EGLSurface surface,
                                            EGLint* numerator,
                                            EGLint* denominator) {
  return driver_->fn.eglGetMscRateANGLEFn(dpy, surface, numerator, denominator);
}

EGLClientBuffer EGLApiBase::eglGetNativeClientBufferANDROIDFn(
    const struct AHardwareBuffer* ahardwarebuffer) {
  return driver_->fn.eglGetNativeClientBufferANDROIDFn(ahardwarebuffer);
}

EGLBoolean EGLApiBase::eglGetNextFrameIdANDROIDFn(EGLDisplay dpy,
                                                  EGLSurface surface,
                                                  EGLuint64KHR* frameId) {
  return driver_->fn.eglGetNextFrameIdANDROIDFn(dpy, surface, frameId);
}

EGLDisplay EGLApiBase::eglGetPlatformDisplayFn(EGLenum platform,
                                               void* native_display,
                                               const EGLAttrib* attrib_list) {
  return driver_->fn.eglGetPlatformDisplayFn(platform, native_display,
                                             attrib_list);
}

__eglMustCastToProperFunctionPointerType EGLApiBase::eglGetProcAddressFn(
    const char* procname) {
  return driver_->fn.eglGetProcAddressFn(procname);
}

EGLBoolean EGLApiBase::eglGetSyncAttribFn(EGLDisplay dpy,
                                          EGLSync sync,
                                          EGLint attribute,
                                          EGLAttrib* value) {
  return driver_->fn.eglGetSyncAttribFn(dpy, sync, attribute, value);
}

EGLBoolean EGLApiBase::eglGetSyncAttribKHRFn(EGLDisplay dpy,
                                             EGLSyncKHR sync,
                                             EGLint attribute,
                                             EGLint* value) {
  return driver_->fn.eglGetSyncAttribKHRFn(dpy, sync, attribute, value);
}

EGLBoolean EGLApiBase::eglGetSyncValuesCHROMIUMFn(EGLDisplay dpy,
                                                  EGLSurface surface,
                                                  EGLuint64CHROMIUM* ust,
                                                  EGLuint64CHROMIUM* msc,
                                                  EGLuint64CHROMIUM* sbc) {
  return driver_->fn.eglGetSyncValuesCHROMIUMFn(dpy, surface, ust, msc, sbc);
}

void EGLApiBase::eglHandleGPUSwitchANGLEFn(EGLDisplay dpy) {
  driver_->fn.eglHandleGPUSwitchANGLEFn(dpy);
}

EGLBoolean EGLApiBase::eglImageFlushExternalEXTFn(
    EGLDisplay dpy,
    EGLImageKHR image,
    const EGLAttrib* attrib_list) {
  return driver_->fn.eglImageFlushExternalEXTFn(dpy, image, attrib_list);
}

EGLBoolean EGLApiBase::eglInitializeFn(EGLDisplay dpy,
                                       EGLint* major,
                                       EGLint* minor) {
  return driver_->fn.eglInitializeFn(dpy, major, minor);
}

EGLint EGLApiBase::eglLabelObjectKHRFn(EGLDisplay display,
                                       EGLenum objectType,
                                       EGLObjectKHR object,
                                       EGLLabelKHR label) {
  return driver_->fn.eglLabelObjectKHRFn(display, objectType, object, label);
}

void EGLApiBase::eglLockVulkanQueueANGLEFn(EGLDisplay dpy) {
  driver_->fn.eglLockVulkanQueueANGLEFn(dpy);
}

EGLBoolean EGLApiBase::eglMakeCurrentFn(EGLDisplay dpy,
                                        EGLSurface draw,
                                        EGLSurface read,
                                        EGLContext ctx) {
  return driver_->fn.eglMakeCurrentFn(dpy, draw, read, ctx);
}

EGLBoolean EGLApiBase::eglPostSubBufferNVFn(EGLDisplay dpy,
                                            EGLSurface surface,
                                            EGLint x,
                                            EGLint y,
                                            EGLint width,
                                            EGLint height) {
  return driver_->fn.eglPostSubBufferNVFn(dpy, surface, x, y, width, height);
}

EGLBoolean EGLApiBase::eglPresentationTimeANDROIDFn(EGLDisplay dpy,
                                                    EGLSurface surface,
                                                    EGLnsecsANDROID time) {
  return driver_->fn.eglPresentationTimeANDROIDFn(dpy, surface, time);
}

EGLenum EGLApiBase::eglQueryAPIFn(void) {
  return driver_->fn.eglQueryAPIFn();
}

EGLBoolean EGLApiBase::eglQueryContextFn(EGLDisplay dpy,
                                         EGLContext ctx,
                                         EGLint attribute,
                                         EGLint* value) {
  return driver_->fn.eglQueryContextFn(dpy, ctx, attribute, value);
}

EGLBoolean EGLApiBase::eglQueryDebugKHRFn(EGLint attribute, EGLAttrib* value) {
  return driver_->fn.eglQueryDebugKHRFn(attribute, value);
}

EGLBoolean EGLApiBase::eglQueryDeviceAttribEXTFn(EGLDeviceEXT device,
                                                 EGLint attribute,
                                                 EGLAttrib* value) {
  return driver_->fn.eglQueryDeviceAttribEXTFn(device, attribute, value);
}

EGLBoolean EGLApiBase::eglQueryDevicesEXTFn(EGLint max_devices,
                                            EGLDeviceEXT* devices,
                                            EGLint* num_devices) {
  return driver_->fn.eglQueryDevicesEXTFn(max_devices, devices, num_devices);
}

const char* EGLApiBase::eglQueryDeviceStringEXTFn(EGLDeviceEXT device,
                                                  EGLint name) {
  return driver_->fn.eglQueryDeviceStringEXTFn(device, name);
}

EGLBoolean EGLApiBase::eglQueryDisplayAttribANGLEFn(EGLDisplay dpy,
                                                    EGLint attribute,
                                                    EGLAttrib* value) {
  return driver_->fn.eglQueryDisplayAttribANGLEFn(dpy, attribute, value);
}

EGLBoolean EGLApiBase::eglQueryDisplayAttribEXTFn(EGLDisplay dpy,
                                                  EGLint attribute,
                                                  EGLAttrib* value) {
  return driver_->fn.eglQueryDisplayAttribEXTFn(dpy, attribute, value);
}

EGLBoolean EGLApiBase::eglQueryDmaBufFormatsEXTFn(EGLDisplay dpy,
                                                  EGLint max_formats,
                                                  EGLint* formats,
                                                  EGLint* num_formats) {
  return driver_->fn.eglQueryDmaBufFormatsEXTFn(dpy, max_formats, formats,
                                                num_formats);
}

EGLBoolean EGLApiBase::eglQueryDmaBufModifiersEXTFn(EGLDisplay dpy,
                                                    EGLint format,
                                                    EGLint max_modifiers,
                                                    EGLuint64KHR* modifiers,
                                                    EGLBoolean* external_only,
                                                    EGLint* num_modifiers) {
  return driver_->fn.eglQueryDmaBufModifiersEXTFn(
      dpy, format, max_modifiers, modifiers, external_only, num_modifiers);
}

EGLBoolean EGLApiBase::eglQueryStreamKHRFn(EGLDisplay dpy,
                                           EGLStreamKHR stream,
                                           EGLenum attribute,
                                           EGLint* value) {
  return driver_->fn.eglQueryStreamKHRFn(dpy, stream, attribute, value);
}

EGLBoolean EGLApiBase::eglQueryStreamu64KHRFn(EGLDisplay dpy,
                                              EGLStreamKHR stream,
                                              EGLenum attribute,
                                              EGLuint64KHR* value) {
  return driver_->fn.eglQueryStreamu64KHRFn(dpy, stream, attribute, value);
}

const char* EGLApiBase::eglQueryStringFn(EGLDisplay dpy, EGLint name) {
  return driver_->fn.eglQueryStringFn(dpy, name);
}

const char* EGLApiBase::eglQueryStringiANGLEFn(EGLDisplay dpy,
                                               EGLint name,
                                               EGLint index) {
  return driver_->fn.eglQueryStringiANGLEFn(dpy, name, index);
}

EGLBoolean EGLApiBase::eglQuerySurfaceFn(EGLDisplay dpy,
                                         EGLSurface surface,
                                         EGLint attribute,
                                         EGLint* value) {
  return driver_->fn.eglQuerySurfaceFn(dpy, surface, attribute, value);
}

EGLBoolean EGLApiBase::eglQuerySurfacePointerANGLEFn(EGLDisplay dpy,
                                                     EGLSurface surface,
                                                     EGLint attribute,
                                                     void** value) {
  return driver_->fn.eglQuerySurfacePointerANGLEFn(dpy, surface, attribute,
                                                   value);
}

void EGLApiBase::eglReacquireHighPowerGPUANGLEFn(EGLDisplay dpy,
                                                 EGLContext ctx) {
  driver_->fn.eglReacquireHighPowerGPUANGLEFn(dpy, ctx);
}

void EGLApiBase::eglReleaseExternalContextANGLEFn(EGLDisplay dpy) {
  driver_->fn.eglReleaseExternalContextANGLEFn(dpy);
}

void EGLApiBase::eglReleaseHighPowerGPUANGLEFn(EGLDisplay dpy, EGLContext ctx) {
  driver_->fn.eglReleaseHighPowerGPUANGLEFn(dpy, ctx);
}

EGLBoolean EGLApiBase::eglReleaseTexImageFn(EGLDisplay dpy,
                                            EGLSurface surface,
                                            EGLint buffer) {
  return driver_->fn.eglReleaseTexImageFn(dpy, surface, buffer);
}

EGLBoolean EGLApiBase::eglReleaseThreadFn(void) {
  return driver_->fn.eglReleaseThreadFn();
}

void EGLApiBase::eglSetBlobCacheFuncsANDROIDFn(EGLDisplay dpy,
                                               EGLSetBlobFuncANDROID set,
                                               EGLGetBlobFuncANDROID get) {
  driver_->fn.eglSetBlobCacheFuncsANDROIDFn(dpy, set, get);
}

void EGLApiBase::eglSetValidationEnabledANGLEFn(EGLBoolean validationState) {
  driver_->fn.eglSetValidationEnabledANGLEFn(validationState);
}

EGLBoolean EGLApiBase::eglStreamAttribKHRFn(EGLDisplay dpy,
                                            EGLStreamKHR stream,
                                            EGLenum attribute,
                                            EGLint value) {
  return driver_->fn.eglStreamAttribKHRFn(dpy, stream, attribute, value);
}

EGLBoolean EGLApiBase::eglStreamConsumerAcquireKHRFn(EGLDisplay dpy,
                                                     EGLStreamKHR stream) {
  return driver_->fn.eglStreamConsumerAcquireKHRFn(dpy, stream);
}

EGLBoolean EGLApiBase::eglStreamConsumerGLTextureExternalAttribsNVFn(
    EGLDisplay dpy,
    EGLStreamKHR stream,
    EGLAttrib* attrib_list) {
  return driver_->fn.eglStreamConsumerGLTextureExternalAttribsNVFn(dpy, stream,
                                                                   attrib_list);
}

EGLBoolean EGLApiBase::eglStreamConsumerGLTextureExternalKHRFn(
    EGLDisplay dpy,
    EGLStreamKHR stream) {
  return driver_->fn.eglStreamConsumerGLTextureExternalKHRFn(dpy, stream);
}

EGLBoolean EGLApiBase::eglStreamConsumerReleaseKHRFn(EGLDisplay dpy,
                                                     EGLStreamKHR stream) {
  return driver_->fn.eglStreamConsumerReleaseKHRFn(dpy, stream);
}

EGLBoolean EGLApiBase::eglStreamPostD3DTextureANGLEFn(
    EGLDisplay dpy,
    EGLStreamKHR stream,
    void* texture,
    const EGLAttrib* attrib_list) {
  return driver_->fn.eglStreamPostD3DTextureANGLEFn(dpy, stream, texture,
                                                    attrib_list);
}

EGLBoolean EGLApiBase::eglSurfaceAttribFn(EGLDisplay dpy,
                                          EGLSurface surface,
                                          EGLint attribute,
                                          EGLint value) {
  return driver_->fn.eglSurfaceAttribFn(dpy, surface, attribute, value);
}

EGLBoolean EGLApiBase::eglSwapBuffersFn(EGLDisplay dpy, EGLSurface surface) {
  return driver_->fn.eglSwapBuffersFn(dpy, surface);
}

EGLBoolean EGLApiBase::eglSwapBuffersWithDamageKHRFn(EGLDisplay dpy,
                                                     EGLSurface surface,
                                                     EGLint* rects,
                                                     EGLint n_rects) {
  return driver_->fn.eglSwapBuffersWithDamageKHRFn(dpy, surface, rects,
                                                   n_rects);
}

EGLBoolean EGLApiBase::eglSwapIntervalFn(EGLDisplay dpy, EGLint interval) {
  return driver_->fn.eglSwapIntervalFn(dpy, interval);
}

EGLBoolean EGLApiBase::eglTerminateFn(EGLDisplay dpy) {
  return driver_->fn.eglTerminateFn(dpy);
}

void EGLApiBase::eglUnlockVulkanQueueANGLEFn(EGLDisplay dpy) {
  driver_->fn.eglUnlockVulkanQueueANGLEFn(dpy);
}

EGLBoolean EGLApiBase::eglWaitClientFn(void) {
  return driver_->fn.eglWaitClientFn();
}

EGLBoolean EGLApiBase::eglWaitGLFn(void) {
  return driver_->fn.eglWaitGLFn();
}

EGLBoolean EGLApiBase::eglWaitNativeFn(EGLint engine) {
  return driver_->fn.eglWaitNativeFn(engine);
}

EGLint EGLApiBase::eglWaitSyncFn(EGLDisplay dpy, EGLSync sync, EGLint flags) {
  return driver_->fn.eglWaitSyncFn(dpy, sync, flags);
}

EGLint EGLApiBase::eglWaitSyncKHRFn(EGLDisplay dpy,
                                    EGLSyncKHR sync,
                                    EGLint flags) {
  return driver_->fn.eglWaitSyncKHRFn(dpy, sync, flags);
}

void EGLApiBase::eglWaitUntilWorkScheduledANGLEFn(EGLDisplay dpy) {
  driver_->fn.eglWaitUntilWorkScheduledANGLEFn(dpy);
}

}  // namespace gl
