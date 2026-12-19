// Copyright 2024 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_WINDOW_RUNNER_H_
#define CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_WINDOW_RUNNER_H_
#pragma once

#include <memory>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "cef/include/cef_client.h"

class CefBrowserHostBase;
class CefDevToolsFrontend;

// Parameters passed to ShowDevTools.
struct CefShowDevToolsParams {
  CefShowDevToolsParams(const CefWindowInfo& windowInfo,
                        CefRefPtr<CefClient> client,
                        const CefBrowserSettings& settings,
                        const CefPoint& inspect_element_at)
      : window_info_(windowInfo),
        client_(client),
        settings_(settings),
        inspect_element_at_(inspect_element_at) {}

  CefWindowInfo window_info_;
  CefRefPtr<CefClient> client_;
  CefBrowserSettings settings_;
  CefPoint inspect_element_at_;
};

// Creates and runs the DevTools frontend for one inspected browser. Only
// accessed on the UI thread.
//
// vimbrowser: the frontend is an Alloy-style browser (CefDevToolsFrontend),
// never a Chrome-style DevTools Browser window.
class CefDevToolsWindowRunner final {
 public:
  CefDevToolsWindowRunner();
  ~CefDevToolsWindowRunner();

  CefDevToolsWindowRunner(const CefDevToolsWindowRunner&) = delete;
  CefDevToolsWindowRunner& operator=(const CefDevToolsWindowRunner&) =
      delete;

  void ShowDevTools(CefBrowserHostBase* opener,
                    std::unique_ptr<CefShowDevToolsParams> params);
  void CloseDevTools();
  bool HasDevTools();

 private:
  void OnFrontendDestroyed();

  // Deletes itself with its WebContents.
  raw_ptr<CefDevToolsFrontend> devtools_frontend_ = nullptr;

  base::WeakPtrFactory<CefDevToolsWindowRunner> weak_ptr_factory_{this};
};

#endif  // CEF_LIBCEF_BROWSER_DEVTOOLS_DEVTOOLS_WINDOW_RUNNER_H_
