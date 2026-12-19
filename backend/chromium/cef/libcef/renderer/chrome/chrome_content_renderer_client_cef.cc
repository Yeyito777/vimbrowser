// Copyright 2020 The Chromium Embedded Framework Authors.
// Portions copyright 2012 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/renderer/chrome/chrome_content_renderer_client_cef.h"

#include "cef/libcef/common/app_manager.h"
#include "cef/libcef/common/net/scheme_info.h"
#include "cef/libcef/renderer/blink_glue.h"
#include "cef/libcef/renderer/frame_endpoint.h"
#include "cef/libcef/renderer/thread_util.h"
#include "components/pdf/renderer/internal_plugin_renderer_helpers.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_thread.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_security_policy.h"
#include "third_party/blink/public/web/web_view.h"

ChromeContentRendererClientCef::ChromeContentRendererClientCef() = default;

ChromeContentRendererClientCef::~ChromeContentRendererClientCef() = default;

scoped_refptr<base::SingleThreadTaskRunner>
ChromeContentRendererClientCef::GetCurrentTaskRunner() {
  // Check if currently on the render thread.
  if (CEF_CURRENTLY_ON_RT()) {
    return render_task_runner_;
  }
  return nullptr;
}

void ChromeContentRendererClientCef::RenderThreadStarted() {
  ChromeContentRendererClient::RenderThreadStarted();

  render_task_runner_ = base::SingleThreadTaskRunner::GetCurrentDefault();
}

void ChromeContentRendererClientCef::RenderThreadConnected() {
  ChromeContentRendererClient::RenderThreadConnected();

  for (const auto& info : *CefAppManager::Get()->GetCustomSchemes()) {
    auto scheme = blink::WebString::FromUTF8(info.scheme_name);
    if (info.is_display_isolated) {
      blink::WebSecurityPolicy::RegisterURLSchemeAsDisplayIsolated(scheme);
    }
    if (info.is_fetch_enabled) {
      blink_glue::RegisterURLSchemeAsSupportingFetchAPI(scheme);
    }
  }
}

void ChromeContentRendererClientCef::RenderFrameCreated(
    content::RenderFrame* render_frame) {
  // The HTML viewer is a regular isolated frame. Never expose the shell
  // channel in the PDFium process itself.
  if (!pdf::IsPdfRenderer()) {
    CefFrameEndpoint::Register(render_frame);
  }
  ChromeContentRendererClient::RenderFrameCreated(render_frame);
}

void ChromeContentRendererClientCef::WebViewCreated(
    blink::WebView* web_view,
    bool was_created_by_renderer,
    const url::Origin* outermost_origin) {
  ChromeContentRendererClient::WebViewCreated(web_view, was_created_by_renderer,
                                              outermost_origin);
#if BUILDFLAG(IS_MAC)
  // The shell always hosts windowed views.
  if (!pdf::IsPdfRenderer()) {
    blink_glue::SetUseExternalPopupMenus(web_view, true);
  }
#endif
  web_view->SetMovePictureInPictureEnabled(false);
  web_view->SetAllowPictureInPictureWithoutUserActivation(false);
}
