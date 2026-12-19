// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#include "cef/libcef/browser/browser_info_manager.h"

#include <algorithm>
#include <utility>

#include "base/logging.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/thread_util.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"

namespace {

CefBrowserInfoManager* g_info_manager = nullptr;

}  // namespace

CefBrowserInfoManager::CefBrowserInfoManager() {
  DCHECK(!g_info_manager);
  g_info_manager = this;
}

CefBrowserInfoManager::~CefBrowserInfoManager() {
  DCHECK(browser_info_list_.empty());
  g_info_manager = nullptr;
}

// static
CefBrowserInfoManager* CefBrowserInfoManager::GetInstance() {
  return g_info_manager;
}

scoped_refptr<CefBrowserInfo> CefBrowserInfoManager::CreateBrowserInfo(
    bool is_popup) {
  base::AutoLock lock_scope(browser_info_lock_);
  auto browser_info = base::MakeRefCounted<CefBrowserInfo>(
      ++next_browser_id_, is_popup);
  browser_info_list_.push_back(browser_info);
  return browser_info;
}

CefBrowserInfoManager::BrowserInfoList::iterator
CefBrowserInfoManager::LowerBound(int browser_id) {
  browser_info_lock_.AssertAcquired();
  return std::ranges::lower_bound(browser_info_list_, browser_id, {},
                                  &CefBrowserInfo::browser_id);
}

scoped_refptr<CefBrowserInfo> CefBrowserInfoManager::GetBrowserInfoById(
    int browser_id) {
  base::AutoLock lock_scope(browser_info_lock_);
  auto it = LowerBound(browser_id);
  if (it == browser_info_list_.end() || (*it)->browser_id() != browser_id) {
    return nullptr;
  }
  return *it;
}

void CefBrowserInfoManager::RemoveBrowserInfo(
    scoped_refptr<CefBrowserInfo> browser_info) {
  base::AutoLock lock_scope(browser_info_lock_);
  auto it = LowerBound(browser_info->browser_id());
  if (it != browser_info_list_.end() && *it == browser_info) {
    browser_info_list_.erase(it);
    return;
  }
  DCHECK(false);
}

void CefBrowserInfoManager::DestroyAllBrowsers() {
  auto list = GetBrowserInfoList();

  // Destroy any remaining browser windows.
  if (!list.empty()) {
    for (const auto& browser_info : list) {
      CefRefPtr<CefBrowserHostBase> browser = browser_info->browser();
      DCHECK(browser.get());
      if (browser.get()) {
        // DestroyBrowser will call RemoveBrowserInfo.
        browser->DestroyBrowser();
      }
    }
  }

#if DCHECK_IS_ON()
  {
    // Verify that all browser windows have been destroyed.
    base::AutoLock lock_scope(browser_info_lock_);
    DCHECK(browser_info_list_.empty());
  }
#endif
}

bool CefBrowserInfoManager::MaybeAllowNavigation(
    content::RenderFrameHost* opener,
    const content::OpenURLParams& params,
    CefRefPtr<CefBrowserHostBase>& browser_out) const {
  CEF_REQUIRE_UIT();

  auto browser = CefBrowserHostBase::GetBrowserForHost(opener);
  if (!browser) {
    // Print preview uses a modal dialog where we don't own the WebContents.
    // Allow that navigation to proceed.
    return true;
  }

  if (!browser->MaybeAllowNavigation(opener, params)) {
    return false;
  }

  browser_out = browser;
  return true;
}

// static
bool CefBrowserInfoManager::IsExcludedFrameHost(content::RenderFrameHost* rfh) {
  CEF_REQUIRE_UIT();
  DCHECK(rfh);

  return rfh->GetProcess()->IsPdf();
}

CefBrowserInfoManager::BrowserInfoList
CefBrowserInfoManager::GetBrowserInfoList() {
  base::AutoLock lock_scope(browser_info_lock_);
  return browser_info_list_;
}
