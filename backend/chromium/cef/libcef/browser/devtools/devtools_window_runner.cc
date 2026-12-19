// Copyright 2024 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/devtools/devtools_window_runner.h"

#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/devtools/devtools_frontend.h"
#include "cef/libcef/browser/request_context_impl.h"
#include "cef/libcef/browser/thread_util.h"
#include "chrome/browser/devtools/devtools_availability_checker.h"

CefDevToolsWindowRunner::CefDevToolsWindowRunner() = default;

CefDevToolsWindowRunner::~CefDevToolsWindowRunner() {
  // The inspected browser is going away; so is its DevTools frontend.
  CloseDevTools();
}

void CefDevToolsWindowRunner::ShowDevTools(
    CefBrowserHostBase* opener,
    std::unique_ptr<CefShowDevToolsParams> params) {
  CEF_REQUIRE_UIT();
  auto* web_contents = opener->GetWebContents();
  if (!web_contents) {
    return;
  }

  auto* profile = CefRequestContextImpl::GetProfile(opener->request_context());
  if (!IsInspectionAllowed(profile, web_contents)) {
    LOG(WARNING) << "DevTools is not allowed for this browser";
    return;
  }

  // Focus the existing DevTools frontend or create a new one.
  if (devtools_frontend_) {
    if (!params->inspect_element_at_.IsEmpty()) {
      devtools_frontend_->InspectElementAt(params->inspect_element_at_.x,
                                           params->inspect_element_at_.y);
    }
    devtools_frontend_->Focus();
    return;
  }

  devtools_frontend_ = CefDevToolsFrontend::Show(
      opener, params->window_info_, params->client_, params->settings_,
      params->inspect_element_at_,
      base::BindOnce(&CefDevToolsWindowRunner::OnFrontendDestroyed,
                     weak_ptr_factory_.GetWeakPtr()));
}

void CefDevToolsWindowRunner::CloseDevTools() {
  CEF_REQUIRE_UIT();
  if (devtools_frontend_) {
    devtools_frontend_->Close();
  }
}

bool CefDevToolsWindowRunner::HasDevTools() {
  CEF_REQUIRE_UIT();
  return !!devtools_frontend_;
}

void CefDevToolsWindowRunner::OnFrontendDestroyed() {
  CEF_REQUIRE_UIT();
  devtools_frontend_ = nullptr;
}
