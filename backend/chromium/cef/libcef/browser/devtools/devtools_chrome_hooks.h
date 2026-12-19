// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_CHROME_HOOKS_H_
#define CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_CHROME_HOOKS_H_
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

// vimbrowser: opening DevTools belongs to the client (it docks the frontend
// next to the page), so Chrome's own entry points (CDP Target.openDevTools,
// --auto-open-devtools-for-tabs, DevTools for popups of an inspected page)
// never create a frontend; they only find and focus one the client opened.
// Returns the WebContents of the DevTools frontend inspecting |inspected|, or
// nullptr if it has none.
content::WebContents* GetDevToolsFrontend(content::WebContents* inspected);

// Focuses the DevTools frontend inspecting |inspected|. Returns false if it
// has none.
bool FocusDevToolsFrontend(content::WebContents* inspected);

}  // namespace cef

#endif  // CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_CHROME_HOOKS_H_
