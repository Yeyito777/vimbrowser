// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_BROWSER_INFO_MANAGER_H_
#define CEF_LIBCEF_BROWSER_BROWSER_INFO_MANAGER_H_
#pragma once

#include <vector>

#include "base/synchronization/lock.h"
#include "cef/libcef/browser/browser_info.h"

namespace content {
struct OpenURLParams;
class RenderFrameHost;
}  // namespace content

class CefBrowserHostBase;

// Singleton object for managing BrowserInfo instances.
class CefBrowserInfoManager {
 public:
  CefBrowserInfoManager();

  CefBrowserInfoManager(const CefBrowserInfoManager&) = delete;
  CefBrowserInfoManager& operator=(const CefBrowserInfoManager&) = delete;

  ~CefBrowserInfoManager();

  // Returns this singleton instance of this class.
  static CefBrowserInfoManager* GetInstance();

  // Popups and ordinary tabs use the same browser-side identity.
  scoped_refptr<CefBrowserInfo> CreateBrowserInfo(bool is_popup);

  // Called from CefBrowserHostBase::DestroyBrowser() when a browser is
  // destroyed.
  void RemoveBrowserInfo(scoped_refptr<CefBrowserInfo> browser_info);

  // Called from CefContext::FinishShutdownOnUIThread() to destroy all browsers.
  void DestroyAllBrowsers();

  // Return one owning reference without retaining the other tabs.
  scoped_refptr<CefBrowserInfo> GetBrowserInfoById(int browser_id);

  // Returns all existing CefBrowserInfo objects.
  using BrowserInfoList = std::vector<scoped_refptr<CefBrowserInfo>>;
  BrowserInfoList GetBrowserInfoList();

  // Returns true if the navigation should be allowed to proceed, or false if
  // the navigation will instead be sent via OpenURLFromTab. If allowed,
  // |browser| will be set to the target browser if any.
  bool MaybeAllowNavigation(content::RenderFrameHost* opener,
                            const content::OpenURLParams& params,
                            CefRefPtr<CefBrowserHostBase>& browser) const;

  // Returns true if |rfh| should be excluded (no FrameHost created).
  static bool IsExcludedFrameHost(content::RenderFrameHost* rfh);

 private:
  mutable base::Lock browser_info_lock_;

  // Access to the below members must be protected by |browser_info_lock_|.

  // IDs increase while holding the insertion lock.
  // Erasure preserves creation order, including gaps from closed popups.
  BrowserInfoList::iterator LowerBound(int browser_id);
  BrowserInfoList browser_info_list_;
  int next_browser_id_ = 0;
};

#endif  // CEF_LIBCEF_BROWSER_BROWSER_INFO_MANAGER_H_
