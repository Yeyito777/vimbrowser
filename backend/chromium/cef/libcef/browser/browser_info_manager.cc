// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#include "cef/libcef/browser/browser_info_manager.h"

#include <algorithm>
#include <utility>

#include "base/command_line.h"
#include "base/logging.h"
#include "base/task/sequenced_task_runner.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/browser_platform_delegate.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/frame_util.h"
#include "cef/libcef/common/values_impl.h"
#include "content/public/browser/child_process_host.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"

namespace {

void TranslatePopupFeatures(const blink::mojom::WindowFeatures& webKitFeatures,
                            CefPopupFeatures& features) {
  features.x = static_cast<int>(webKitFeatures.bounds.x());
  features.xSet = webKitFeatures.has_x;
  features.y = static_cast<int>(webKitFeatures.bounds.y());
  features.ySet = webKitFeatures.has_y;
  features.width = static_cast<int>(webKitFeatures.bounds.width());
  features.widthSet = webKitFeatures.has_width;
  features.height = static_cast<int>(webKitFeatures.bounds.height());
  features.heightSet = webKitFeatures.has_height;

  features.isPopup = webKitFeatures.is_popup;
}

CefBrowserInfoManager* g_info_manager = nullptr;

}  // namespace

CefBrowserInfoManager::PendingPopup::~PendingPopup() {
  CEF_REQUIRE_UIT();
  if (step != CREATION_COMPLETE && !aborted_callback.is_null()) {
    // Notify of pending popup abort.
    std::move(aborted_callback).Run();
  }
}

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

bool CefBrowserInfoManager::CanCreateWindow(
    content::RenderFrameHost* opener,
    const GURL& target_url,
    const content::Referrer& referrer,
    const std::string& frame_name,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& features,
    bool user_gesture,
    bool opener_suppressed,
    bool* no_javascript_access) {
  CEF_REQUIRE_UIT();

  content::OpenURLParams params(target_url, referrer, disposition,
                                ui::PAGE_TRANSITION_LINK,
                                /*is_renderer_initiated=*/true);
  params.user_gesture = user_gesture;

  CefRefPtr<CefBrowserHostBase> browser;
  if (!MaybeAllowNavigation(opener, params, browser) || !browser) {
    // Cancel the popup.
    return false;
  }

  CefRefPtr<CefClient> client = browser->GetClient();
  bool allow = true;
  bool handled = false;

  CefWindowInfo window_info;
  CefBrowserCreateParams::InitWindowInfo(&window_info, browser.get());

  auto pending_popup = std::make_unique<CefBrowserInfoManager::PendingPopup>();
  pending_popup->step = PendingPopup::CAN_CREATE_WINDOW;
  pending_popup->opener_global_id = opener->GetGlobalId();
  pending_popup->target_url = target_url;
  pending_popup->target_frame_name = frame_name;

  // Start with the current browser's settings.
  pending_popup->client = client;
  pending_popup->settings = browser->settings();

  // With Chrome style, we want to use default popup Browser creation
  // for document picture-in-picture.
  pending_popup->use_default_browser_creation =
      disposition == WindowOpenDisposition::NEW_PICTURE_IN_PICTURE;

  if (client.get()) {
    CefRefPtr<CefLifeSpanHandler> handler = client->GetLifeSpanHandler();
    if (handler.get()) {
      CefRefPtr<CefFrame> opener_frame = browser->GetFrameForHost(opener);
      DCHECK(opener_frame);

      CefPopupFeatures cef_features;
      TranslatePopupFeatures(features, cef_features);

      // Default to the size from the popup features.
      if (cef_features.xSet) {
        window_info.bounds.x = cef_features.x;
      }
      if (cef_features.ySet) {
        window_info.bounds.y = cef_features.y;
      }
      if (cef_features.widthSet) {
        window_info.bounds.width = cef_features.width;
      }
      if (cef_features.heightSet) {
        window_info.bounds.height = cef_features.height;
      }

      const int popup_id = browser->GetNextPopupId();

      allow = !handler->OnBeforePopup(
          browser.get(), opener_frame, popup_id,
          pending_popup->target_url.spec(), pending_popup->target_frame_name,
          static_cast<cef_window_open_disposition_t>(disposition), user_gesture,
          cef_features, window_info, pending_popup->client,
          pending_popup->settings, pending_popup->extra_info,
          no_javascript_access);
      handled = true;

      if (allow) {
        // The parent browser may be destroyed during popup creation, so don't
        // bind a direct reference.
        pending_popup->aborted_callback = base::BindOnce(
            [](int browser_id, int popup_id) {
              LOG(WARNING) << "Pending popup " << popup_id
                           << " aborted for browser " << browser_id;
              if (auto browser =
                      CefBrowserHostBase::GetBrowserForBrowserId(browser_id)) {
                if (auto client = browser->GetClient()) {
                  if (auto handler = client->GetLifeSpanHandler()) {
                    handler->OnBeforePopupAborted(browser.get(), popup_id);
                  }
                }
              }
            },
            browser->GetIdentifier(), popup_id);
      }
    }
  }

  if (allow) {
    CefBrowserCreateParams create_params;
    create_params.MaybeSetWindowInfo(window_info, /*allow_alloy_style=*/true,
                                     /*allow_chrome_style=*/true);

    if (!handled) {
      // Use default Browser creation with Chrome style if OnBeforePopup was
      // unhandled.
      // TODO(chrome): Expose a mechanism for the client to choose default
      // creation.
      pending_popup->use_default_browser_creation = true;
    }

    create_params.popup_with_views_hosted_opener = ShouldCreateViewsHostedPopup(
        browser, pending_popup->use_default_browser_creation);

    // Potentially use Alloy style.
    create_params.popup_with_alloy_style_opener = browser->IsAlloyStyle();

    create_params.settings = pending_popup->settings;
    create_params.client = pending_popup->client;
    create_params.extra_info = pending_popup->extra_info;

    pending_popup->platform_delegate =
        CefBrowserPlatformDelegate::Create(create_params);
    CHECK(pending_popup->platform_delegate.get());

    // Expect runtime style to match.
    pending_popup->alloy_style = !create_params.IsChromeStyle();
    CHECK_EQ(pending_popup->alloy_style,
             pending_popup->platform_delegate->IsAlloyStyle());

    // Between the calls to CanCreateWindow and GetCustomWebContentsView
    // RenderViewHostImpl::CreateNewWindow() will call
    // RenderProcessHostImpl::FilterURL() which, in the case of "javascript:"
    // URIs, rewrites the URL to "about:blank". We need to apply the same filter
    // otherwise GetCustomWebContentsView will fail to retrieve the PopupInfo.
    opener->GetProcess()->FilterURL(false, &pending_popup->target_url);

    pending_create_popup_ = pending_popup.get();

    // Need to Push here because WebContentsCreated may be called before
    // CreateWindowResult.
    PushPendingPopup(std::move(pending_popup));
  }

  return allow;
}

void CefBrowserInfoManager::CreateWindowResult(content::RenderFrameHost* opener,
                                               bool success) {
  // This method is called during RenderFrameHostImpl::CreateNewWindow execution
  // (if CanCreateWindow returns true) with three possible states:
  // 1. Before WebContentsCreated with |success=false|. This is the normal
  //    failure case where the pending popup will be canceled. For example, if a
  //    file select dialog is active.
  // 2. After WebContentsCreated/AddWebContents with |success=true|. This is the
  //    normal success case where OnAfterCreated has already been called.
  // 3. After WebContentsCreated/AddWebContents with |success=false|. This is
  //    the failure case where a WebContents won't have an opener from the
  //    renderer's perspective (for example, with JavaScript access disabled or
  //    no-referrer links). The WebContents is still valid, will navigate
  //    normally, and OnAfterCreated has already been called.
  if (!success && pending_create_popup_) {
    const auto* popup = pending_create_popup_.get();
    pending_create_popup_ = nullptr;

    // Cancel the pending popup.
    std::erase_if(pending_popup_list_, [popup](const auto& popup_ptr) {
      return popup_ptr.get() == popup;
    });
  }
}

void CefBrowserInfoManager::GetCustomWebContentsView(
    const GURL& target_url,
    const content::GlobalRenderFrameHostId& opener_global_id,
    raw_ptr<content::WebContentsView>* view,
    raw_ptr<content::RenderViewHostDelegateView>* delegate_view) {
  CEF_REQUIRE_UIT();

  auto pending_popup = PopPendingPopup(PendingPopup::CAN_CREATE_WINDOW,
                                       PendingPopup::CAN_CREATE_WINDOW,
                                       opener_global_id, target_url);
  DCHECK(pending_popup.get());
  DCHECK(pending_popup->platform_delegate.get());

  if (pending_popup->platform_delegate->IsWindowless()) {
    pending_popup->platform_delegate->CreateViewForWebContents(view,
                                                               delegate_view);
  }

  pending_popup->step = PendingPopup::GET_CUSTOM_WEB_CONTENTS_VIEW;
  PushPendingPopup(std::move(pending_popup));
}

void CefBrowserInfoManager::WebContentsCreated(
    const GURL& target_url,
    const content::GlobalRenderFrameHostId& opener_global_id,
    CefBrowserSettings& settings,
    CefRefPtr<CefClient>& client,
    std::unique_ptr<CefBrowserPlatformDelegate>& platform_delegate,
    CefRefPtr<CefDictionaryValue>& extra_info,
    content::WebContents* new_contents) {
  CEF_REQUIRE_UIT();

  pending_create_popup_ = nullptr;

  // GET_CUSTOM_WEB_CONTENTS_VIEW is only used with Alloy style.
  auto pending_popup = PopPendingPopup(
      PendingPopup::GET_CUSTOM_WEB_CONTENTS_VIEW,
      PendingPopup::CAN_CREATE_WINDOW, opener_global_id, target_url);
  DCHECK(pending_popup.get());
  DCHECK(pending_popup->platform_delegate.get());

  settings = pending_popup->settings;
  client = pending_popup->client;
  platform_delegate = std::move(pending_popup->platform_delegate);
  extra_info = pending_popup->extra_info;

  // AddWebContents (the next step) is only used with Chrome style.
  if (!pending_popup->alloy_style) {
    pending_popup->step = PendingPopup::WEB_CONTENTS_CREATED;
    pending_popup->new_contents = new_contents;
    PushPendingPopup(std::move(pending_popup));
  } else {
    pending_popup->step = PendingPopup::CREATION_COMPLETE;
  }
}

bool CefBrowserInfoManager::AddWebContents(content::WebContents* new_contents) {
  CEF_REQUIRE_UIT();

  // Pending popup information may be missing in cases where
  // chrome::AddWebContents is called directly from the Chrome UI (profile
  // settings, etc).
  auto pending_popup =
      PopPendingPopup(PendingPopup::WEB_CONTENTS_CREATED,
                      PendingPopup::WEB_CONTENTS_CREATED, new_contents);
  if (pending_popup) {
    DCHECK(!pending_popup->alloy_style);
    pending_popup->step = PendingPopup::CREATION_COMPLETE;
    return !pending_popup->use_default_browser_creation;
  }

  // Proceed with default handling.
  return false;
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

scoped_refptr<CefBrowserInfo> CefBrowserInfoManager::GetBrowserInfo(
    const content::GlobalRenderFrameHostId& global_id) {
  base::AutoLock lock_scope(browser_info_lock_);
  return GetBrowserInfoInternal(global_id);
}

scoped_refptr<CefBrowserInfo> CefBrowserInfoManager::GetBrowserInfo(
    const content::GlobalRenderFrameHostToken& global_token) {
  base::AutoLock lock_scope(browser_info_lock_);
  return GetBrowserInfoInternal(global_token);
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
bool CefBrowserInfoManager::ShouldCreateViewsHostedPopup(
    CefRefPtr<CefBrowserHostBase> opener,
    bool use_default_browser_creation) {
  if (CefContext::Get()->settings().use_views_default_popup) {
    return true;
  }

  // In most cases, Views-hosted browsers should create Views-hosted popups
  // and native browsers should use default popup handling. With Chrome
  // style, we should additionally use default handling (a) when using an
  // external parent and (b) when using default Browser creation.
  return opener->HasView() &&
         !opener->platform_delegate()->HasExternalParent() &&
         !use_default_browser_creation;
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

void CefBrowserInfoManager::RenderProcessHostDestroyed(
    content::RenderProcessHost* host) {
  CEF_REQUIRE_UIT();

  host->RemoveObserver(this);

  const content::ChildProcessId render_process_id = host->GetID();
  DCHECK(!render_process_id.is_null());

  // Remove all pending popups that reference the destroyed host as the opener.
  std::erase_if(
      pending_popup_list_, [render_process_id](const auto& popup_ptr) {
        return popup_ptr->opener_global_id.child_id == render_process_id;
      });
}

void CefBrowserInfoManager::PushPendingPopup(
    std::unique_ptr<PendingPopup> popup) {
  CEF_REQUIRE_UIT();
  pending_popup_list_.push_back(std::move(popup));
}

std::unique_ptr<CefBrowserInfoManager::PendingPopup>
CefBrowserInfoManager::PopPendingPopup(
    PendingPopup::Step previous_step_alloy,
    PendingPopup::Step previous_step_chrome,
    const content::GlobalRenderFrameHostId& opener_global_id,
    const GURL& target_url) {
  CEF_REQUIRE_UIT();
  DCHECK(frame_util::IsValidGlobalId(opener_global_id));
  DCHECK_LE(previous_step_alloy, PendingPopup::GET_CUSTOM_WEB_CONTENTS_VIEW);
  DCHECK_LE(previous_step_chrome, PendingPopup::GET_CUSTOM_WEB_CONTENTS_VIEW);

  PendingPopupList::iterator it = pending_popup_list_.begin();
  for (; it != pending_popup_list_.end(); ++it) {
    PendingPopup* popup = it->get();
    const auto previous_step =
        popup->alloy_style ? previous_step_alloy : previous_step_chrome;

    if (popup->step == previous_step &&
        popup->opener_global_id == opener_global_id &&
        popup->target_url == target_url) {
      // Transfer ownership of the pointer.
      it->release();
      pending_popup_list_.erase(it);
      return base::WrapUnique(popup);
    }
  }

  return nullptr;
}

std::unique_ptr<CefBrowserInfoManager::PendingPopup>
CefBrowserInfoManager::PopPendingPopup(PendingPopup::Step previous_step_alloy,
                                       PendingPopup::Step previous_step_chrome,
                                       content::WebContents* new_contents) {
  CEF_REQUIRE_UIT();
  DCHECK_GE(previous_step_alloy, PendingPopup::WEB_CONTENTS_CREATED);
  DCHECK_GE(previous_step_chrome, PendingPopup::WEB_CONTENTS_CREATED);

  PendingPopupList::iterator it = pending_popup_list_.begin();
  for (; it != pending_popup_list_.end(); ++it) {
    PendingPopup* popup = it->get();
    const auto previous_step =
        popup->alloy_style ? previous_step_alloy : previous_step_chrome;

    if (popup->step == previous_step && popup->new_contents == new_contents) {
      // Transfer ownership of the pointer.
      it->release();
      pending_popup_list_.erase(it);
      return base::WrapUnique(popup);
    }
  }

  return nullptr;
}

scoped_refptr<CefBrowserInfo> CefBrowserInfoManager::GetBrowserInfoInternal(
    const content::GlobalRenderFrameHostId& global_id) {
  browser_info_lock_.AssertAcquired();

  if (!frame_util::IsValidGlobalId(global_id)) {
    return nullptr;
  }

  for (const auto& browser_info : browser_info_list_) {
    auto frame = browser_info->GetFrameForGlobalId(global_id);
    if (frame) {
      return browser_info;
    }
  }

  return nullptr;
}

scoped_refptr<CefBrowserInfo> CefBrowserInfoManager::GetBrowserInfoInternal(
    const content::GlobalRenderFrameHostToken& global_token) {
  browser_info_lock_.AssertAcquired();

  if (!frame_util::IsValidGlobalToken(global_token)) {
    return nullptr;
  }

  for (const auto& browser_info : browser_info_list_) {
    auto frame = browser_info->GetFrameForGlobalToken(global_token);
    if (frame) {
      return browser_info;
    }
  }

  return nullptr;
}
