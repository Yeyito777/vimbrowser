// Copyright 2020 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/chrome/browser_delegate.h"

// vimbrowser: every CEF browser is Alloy-style, so CEF never creates or hosts
// a Chrome Browser window (Chrome style, ChromeBrowserHostImpl). Browsers that
// Chrome code creates by itself get no CEF delegate.

namespace cef {

// static
std::unique_ptr<BrowserDelegate> BrowserDelegate::Create(
    Browser* browser,
    scoped_refptr<CreateParams> cef_params,
    const BrowserWindowInterface* opener) {
  return nullptr;
}

// static
Browser* BrowserDelegate::CreateDevToolsBrowser(
    Profile* profile,
    Browser* opener,
    content::WebContents* inspected_web_contents,
    std::unique_ptr<content::WebContents>& devtools_contents) {
  return nullptr;
}

}  // namespace cef
