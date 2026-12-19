// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_FRONTEND_H_
#define CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_FRONTEND_H_
#pragma once

#include <memory>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "cef/include/cef_client.h"
#include "content/public/browser/web_contents_observer.h"

class AlloyBrowserHostImpl;
class CefBrowserHostBase;
class DevToolsEyeDropper;
class DevToolsUIBindings;

namespace content {
class DevToolsAgentHost;
class WebContents;
}  // namespace content

// vimbrowser: DevTools frontend hosted in an Alloy-style browser.
//
// Chrome's DevToolsWindow needs a Chrome-style Browser window. This instead
// creates an Alloy-style popup browser of the inspected browser (the client
// hosts its BrowserView, e.g. docked next to the page), loads the bundled
// devtools:// frontend and attaches the frontend's DevToolsUIBindings (the
// embedder API Chrome's DevTools uses: preferences, file system, network
// resources, settings...) to the inspected tab's DevToolsAgentHost.
//
// Deletes itself when the frontend WebContents is destroyed.
class CefDevToolsFrontend : public content::WebContentsObserver {
 public:
  CefDevToolsFrontend(const CefDevToolsFrontend&) = delete;
  CefDevToolsFrontend& operator=(const CefDevToolsFrontend&) = delete;

  // Creates the frontend browser for |inspected_browser|. Returns nullptr on
  // failure.
  static CefDevToolsFrontend* Show(CefBrowserHostBase* inspected_browser,
                                   const CefWindowInfo& window_info,
                                   CefRefPtr<CefClient> client,
                                   const CefBrowserSettings& settings,
                                   const CefPoint& inspect_element_at,
                                   base::OnceClosure destroyed_callback);

  // Returns the frontend inspecting |inspected|, if any.
  static CefDevToolsFrontend* ForInspectedContents(
      content::WebContents* inspected);

  content::WebContents* frontend_contents() const { return web_contents(); }

  void InspectElementAt(int x, int y);
  void Focus();
  void Close();

  // Called by the bindings delegate.
  content::WebContents* inspected_contents() const;
  void OnBindingsDestroyed();
  void OnLoadCompleted();
  void OnInspectedContentsClosing();
  void SetEyeDropperActive(bool active);
  void OpenInNewTab(const std::string& url);
  void OpenSearchResultsInNewTab(const std::string& query);
  void ShowCertificateViewer(const std::string& cert_chain);

 private:
  CefDevToolsFrontend(AlloyBrowserHostImpl* frontend_browser,
                      content::WebContents* inspected_contents,
                      const CefPoint& inspect_element_at,
                      base::OnceClosure destroyed_callback);
  ~CefDevToolsFrontend() override;

  // Attaches |bindings_| once the devtools:// WebUI exists.
  void MaybeAttachBindings();
  void ColorPickedInEyeDropper(int r, int g, int b, int a);

  // content::WebContentsObserver (the frontend WebContents):
  void ReadyToCommitNavigation(
      content::NavigationHandle* navigation_handle) override;
  void WebContentsDestroyed() override;

  CefRefPtr<AlloyBrowserHostImpl> frontend_browser_;
  base::WeakPtr<content::WebContents> inspected_contents_;
  scoped_refptr<content::DevToolsAgentHost> agent_host_;
  raw_ptr<DevToolsUIBindings> bindings_ = nullptr;
  std::unique_ptr<DevToolsEyeDropper> eye_dropper_;
  bool show_elements_on_load_ = false;
  bool load_completed_ = false;
  base::OnceClosure destroyed_callback_;

  base::WeakPtrFactory<CefDevToolsFrontend> weak_factory_{this};
};

#endif  // CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_FRONTEND_H_
