// Copyright 2016 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_VIEWS_BROWSER_VIEW_VIEW_H_
#define CEF_LIBCEF_BROWSER_VIEWS_BROWSER_VIEW_VIEW_H_
#pragma once

#include "base/memory/raw_ptr.h"
#include "cef/include/views/cef_browser_view_delegate.h"
#include "cef/libcef/browser/views/view_view.h"
#include "ui/views/controls/webview/webview.h"

// Extend views::WebView with a no-argument constructor as required by the
// CefViewView template.
class WebViewEx : public views::WebView {
  METADATA_HEADER(WebViewEx, views::WebView)

 public:
  WebViewEx() : views::WebView(nullptr) {}
};

class CefBrowserViewImpl;

class CefBrowserViewView
    : public CefViewView<WebViewEx, CefBrowserViewDelegate> {
  METADATA_HEADER(CefBrowserViewView, WebViewEx)

 public:
  using ParentClass = CefViewView<WebViewEx, CefBrowserViewDelegate>;

  CefBrowserViewView(const CefBrowserViewView&) = delete;
  CefBrowserViewView& operator=(const CefBrowserViewView&) = delete;

  // |cef_delegate| may be nullptr. |browser_view| must be non-nullptr.
  CefBrowserViewView(CefBrowserViewDelegate* cef_delegate,
                     CefBrowserViewImpl* browser_view);

  // View methods:
  void ViewHierarchyChanged(
      const views::ViewHierarchyChangedDetails& details) override;
  void OnBoundsChanged(const gfx::Rect& previous_bounds) override;
  void OnGestureEvent(ui::GestureEvent* event) override;
  void AddedToWidget() override;
  void RemovedFromWidget() override;

 private:
  // Not owned by this object.
  raw_ptr<CefBrowserViewImpl> browser_view_;
};

#endif  // CEF_LIBCEF_BROWSER_VIEWS_BROWSER_VIEW_VIEW_H_
