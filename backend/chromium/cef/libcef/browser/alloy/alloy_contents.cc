// Copyright 2024 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/alloy/alloy_contents.h"

#include "cef/libcef/browser/browser_host_base.h"

namespace cef {

bool IsAlloyContents(content::WebContents* contents) {
  auto browser = CefBrowserHostBase::GetBrowserForContents(contents);
  return browser && browser->IsAlloyStyle() &&
         browser->GetWebContents() == contents;
}

}  // namespace cef
