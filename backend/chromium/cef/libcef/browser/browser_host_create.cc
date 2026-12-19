// Copyright (c) 2012 The Chromium Embedded Framework Authors.
// Portions copyright (c) 2011 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/include/cef_browser.h"
#include "cef/libcef/browser/alloy/alloy_browser_host_impl.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/thread_util.h"

// static
CefRefPtr<CefBrowser> CefBrowserHost::GetBrowserByIdentifier(int browser_id) {
  // Verify that the context is in a valid state.
  if (!CONTEXT_STATE_VALID()) {
    DCHECK(false) << "context not valid";
    return nullptr;
  }

  if (browser_id <= 0) {
    return nullptr;
  }

  return CefBrowserHostBase::GetBrowserForBrowserId(browser_id).get();
}

// vimbrowser: every browser is Alloy-style. Chrome style (a Chrome Browser
// window per browser) is not built.
// static
bool CefBrowserCreateParams::IsChromeStyle(const CefWindowInfo* window_info) {
  return false;
}

bool CefBrowserCreateParams::IsChromeStyle() const {
  return false;
}

// static
void CefBrowserCreateParams::InitWindowInfo(CefWindowInfo* window_info,
                                            CefBrowserHostBase* opener) {

  if (opener->IsAlloyStyle()) {
    // Give the popup the same runtime style as the opener.
    window_info->runtime_style = CEF_RUNTIME_STYLE_ALLOY;
  }
}

void CefBrowserCreateParams::MaybeSetWindowInfo(
    const CefWindowInfo& new_window_info,
    bool allow_alloy_style,
    bool allow_chrome_style) {
  if (new_window_info.runtime_style == CEF_RUNTIME_STYLE_CHROME) {
    LOG(ERROR) << "Chrome style is not supported; using Alloy style";
  }
  window_info = std::make_unique<CefWindowInfo>(new_window_info);
  window_info->runtime_style = CEF_RUNTIME_STYLE_ALLOY;
}

// static
CefRefPtr<CefBrowserHostBase> CefBrowserHostBase::Create(
    CefBrowserCreateParams& create_params) {
  auto browser = AlloyBrowserHostImpl::Create(create_params);
  return browser.get();
}
