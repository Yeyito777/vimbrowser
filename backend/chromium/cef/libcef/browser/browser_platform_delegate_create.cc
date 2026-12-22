// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <utility>

#include "base/memory/ptr_util.h"
#include "build/build_config.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/browser_platform_delegate.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/views/browser_platform_delegate_views.h"

#if BUILDFLAG(IS_MAC)
#include "cef/libcef/browser/native/browser_platform_delegate_native_mac.h"
#elif BUILDFLAG(IS_LINUX)
#include "cef/libcef/browser/native/browser_platform_delegate_native_linux.h"
#else
#error A delegate implementation is not available for your platform.
#endif

namespace {

std::unique_ptr<CefBrowserPlatformDelegateNative> CreateNativeDelegate(
    const CefWindowInfo& window_info,
    SkColor background_color) {
#if BUILDFLAG(IS_MAC)
  return std::make_unique<CefBrowserPlatformDelegateNativeMac>(
      window_info, background_color);
#elif BUILDFLAG(IS_LINUX)
  return std::make_unique<CefBrowserPlatformDelegateNativeLinux>(
      window_info, background_color);
#endif
}

}  // namespace

// static
std::unique_ptr<CefBrowserPlatformDelegate> CefBrowserPlatformDelegate::Create(
    const CefBrowserCreateParams& create_params) {
  const SkColor background_color =
      CefContext::Get()->GetBackgroundColor(&create_params.settings);

  // vimbrowser: Alloy style only.
  if (create_params.browser_view ||
      create_params.popup_with_views_hosted_opener) {
    // CefWindowInfo is not used in this case.
    std::unique_ptr<CefBrowserPlatformDelegateNative> native_delegate =
        CreateNativeDelegate(CefWindowInfo(), background_color);
    return std::make_unique<CefBrowserPlatformDelegateViews>(
        std::move(native_delegate),
        static_cast<CefBrowserViewImpl*>(create_params.browser_view.get()));
  } else if (create_params.window_info) {
    std::unique_ptr<CefBrowserPlatformDelegateNative> native_delegate =
        CreateNativeDelegate(*create_params.window_info, background_color);
    return native_delegate;
  }

  DCHECK(false);
  return nullptr;
}
