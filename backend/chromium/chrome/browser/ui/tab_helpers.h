// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TAB_HELPERS_H_
#define CHROME_BROWSER_UI_TAB_HELPERS_H_

class CefBrowserPlatformDelegateAlloy;
class PreviewTab;

namespace content {
class WebContents;
}

namespace prerender {
class ChromeNoStatePrefetchContentsDelegate;
}

namespace tabs {
class TabModel;
}  // namespace tabs

// Common observers for WebContents that load arbitrary web content. Set up
// before navigation, including for prerender and preview. The Alloy delegate
// owns adoption into a real tab and adds the profile's history writer there.
class TabHelpers {
 public:
  static bool AreAttached(content::WebContents* web_contents);

 private:
  friend class CefBrowserPlatformDelegateAlloy;
  friend class prerender::ChromeNoStatePrefetchContentsDelegate;
  friend class PrerenderWebContentsDelegateImpl;
  friend class PreviewTab;
  friend class tabs::TabModel;

  // Idempotent across tab adoption and delegate initialization.
  static void AttachTabHelpers(content::WebContents* web_contents);
};

#endif  // CHROME_BROWSER_UI_TAB_HELPERS_H_
