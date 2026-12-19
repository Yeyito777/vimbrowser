// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui_browser/webui_browser.h"

namespace webui_browser {

// vimbrowser: the WebUI browser window ("Webium") is never created.
bool IsWebUIBrowserEnabled() {
  return false;
}

bool IsBrowserUIWebContents(content::WebContents* web_contents) {
  return false;
}

}  // namespace webui_browser
