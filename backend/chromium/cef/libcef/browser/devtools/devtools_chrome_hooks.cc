// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/devtools/devtools_chrome_hooks.h"

#include "cef/libcef/browser/alloy/alloy_browser_host_impl.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/browser_info.h"
#include "cef/libcef/browser/browser_info_manager.h"
#include "cef/libcef/browser/browser_platform_delegate.h"
#include "cef/libcef/browser/devtools/devtools_frontend.h"
#include "cef/libcef/browser/thread_util.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "url/gurl.h"

namespace cef {

namespace {

// A Views-hosted Alloy browser that is a page tab (not a DevTools frontend).
// Prefers one whose BrowserView is visible: the client's active tab.
CefRefPtr<CefBrowserHostBase> PickOpener(
    content::BrowserContext* browser_context) {
  CefRefPtr<CefBrowserHostBase> fallback;
  for (const auto& info :
       CefBrowserInfoManager::GetInstance()->GetBrowserInfoList()) {
    CefRefPtr<CefBrowserHostBase> browser = info->browser();
    if (!browser || !browser->IsAlloyStyle() || !browser->platform_delegate() ||
        !browser->platform_delegate()->IsViewsHosted()) {
      continue;
    }
    content::WebContents* contents = browser->GetWebContents();
    if (!contents ||
        (browser_context && contents->GetBrowserContext() != browser_context) ||
        contents->GetLastCommittedURL().SchemeIs(content::kChromeDevToolsScheme) ||
        contents->GetVisibleURL().SchemeIs(content::kChromeDevToolsScheme)) {
      continue;
    }
    CefRefPtr<CefBrowserView> view = browser->GetBrowserView();
    if (!view) {
      continue;
    }
    if (view->IsDrawn()) {
      return browser;
    }
    if (!fallback) {
      fallback = browser;
    }
  }
  return fallback;
}

}  // namespace

content::WebContents* CreateDevToolsNewTarget(
    const GURL& url,
    content::BrowserContext* browser_context,
    bool background) {
  CEF_REQUIRE_UIT();
  CefRefPtr<CefBrowserHostBase> opener = PickOpener(browser_context);
  if (!opener) {
    return nullptr;
  }
  CefRefPtr<CefClient> client = opener->GetClient();
  CefRefPtr<CefLifeSpanHandler> handler =
      client ? client->GetLifeSpanHandler() : nullptr;
  if (!handler) {
    return nullptr;
  }

  // Ask the client exactly as for a renderer-created foreground-tab popup.
  const int popup_id = opener->GetNextPopupId();
  CefWindowInfo window_info;
  CefBrowserCreateParams::InitWindowInfo(&window_info, opener.get());
  CefRefPtr<CefClient> new_client = client;
  CefBrowserSettings settings = opener->settings();
  CefRefPtr<CefDictionaryValue> extra_info;
  CefPopupFeatures features;
  bool no_javascript_access = false;
  if (handler->OnBeforePopup(opener.get(), opener->GetMainFrame(), popup_id,
                             url.spec(), CefString(),
                             background ? CEF_WOD_NEW_BACKGROUND_TAB
                                        : CEF_WOD_NEW_FOREGROUND_TAB,
                             /*user_gesture=*/true, features, window_info,
                             new_client, settings, extra_info,
                             &no_javascript_access)) {
    return nullptr;
  }

  CefBrowserCreateParams create_params;
  create_params.MaybeSetWindowInfo(window_info, /*allow_alloy_style=*/true,
                                   /*allow_chrome_style=*/false);
  create_params.popup_with_views_hosted_opener = true;
  create_params.popup_with_alloy_style_opener = true;
  create_params.opener = opener;
  create_params.client = new_client;
  create_params.settings = settings;
  create_params.extra_info = extra_info;
  create_params.request_context = opener->GetRequestContext();
  create_params.url = url.spec();

  CefRefPtr<AlloyBrowserHostImpl> browser =
      AlloyBrowserHostImpl::Create(create_params);
  if (!browser || !browser->GetWebContents()) {
    handler->OnBeforePopupAborted(opener.get(), popup_id);
    return nullptr;
  }
  return browser->GetWebContents();
}

content::WebContents* GetDevToolsFrontend(content::WebContents* inspected) {
  CefDevToolsFrontend* frontend =
      CefDevToolsFrontend::ForInspectedContents(inspected);
  return frontend ? frontend->frontend_contents() : nullptr;
}

bool FocusDevToolsFrontend(content::WebContents* inspected) {
  CefDevToolsFrontend* frontend =
      CefDevToolsFrontend::ForInspectedContents(inspected);
  if (!frontend) {
    return false;
  }
  frontend->Focus();
  return true;
}

}  // namespace cef
