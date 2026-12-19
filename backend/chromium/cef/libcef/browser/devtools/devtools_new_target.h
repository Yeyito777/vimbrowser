// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_NEW_TARGET_H_
#define CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_NEW_TARGET_H_
#pragma once

class GURL;

namespace content {
class BrowserContext;
class WebContents;
}

namespace cef {

// vimbrowser: CDP Target.createTarget. Opens |url| as an ordinary tab of the
// client (an Alloy-style popup of the visible tab, claimed by its
// CefLifeSpanHandler::OnBeforePopup and BrowserView delegate like any
// renderer-created popup) instead of a Chrome-style Browser window. The tab
// opens from a tab in |browser_context| (any context if nullptr). Returns the
// new tab's WebContents, or nullptr if there is no Views-hosted tab to open it
// from or the client refused it.
content::WebContents* CreateDevToolsNewTarget(
    const GURL& url,
    content::BrowserContext* browser_context,
    bool background);

}  // namespace cef

#endif  // CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_NEW_TARGET_H_
