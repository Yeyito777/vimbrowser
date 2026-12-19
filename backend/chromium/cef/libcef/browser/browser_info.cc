// Copyright (c) 2012 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#include "cef/libcef/browser/browser_info.h"

#include <algorithm>
#include <utility>

#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/browser_info_manager.h"
#include "cef/libcef/browser/frame_host_impl.h"
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/frame_util.h"

CefBrowserInfo::CefBrowserInfo(int browser_id, bool is_popup)
    : browser_id_(browser_id), is_popup_(is_popup) {
  DCHECK_GT(browser_id, 0);
}

CefBrowserInfo::~CefBrowserInfo() {
  DCHECK(frames_.empty());
}

CefRefPtr<CefBrowserHostBase> CefBrowserInfo::browser() const {
  base::AutoLock lock_scope(lock_);
  return browser_;
}

bool CefBrowserInfo::IsValid() const {
  base::AutoLock lock_scope(lock_);
  return browser_ && !is_closing_;
}

bool CefBrowserInfo::IsClosing() const {
  base::AutoLock lock_scope(lock_);
  return is_closing_;
}

void CefBrowserInfo::SetBrowser(CefRefPtr<CefBrowserHostBase> browser) {
  base::AutoLock lock_scope(lock_);
  DCHECK(browser);
  DCHECK(!browser_);

  browser_ = std::move(browser);
}

void CefBrowserInfo::SetClosing() {
  base::AutoLock lock_scope(lock_);
  is_closing_ = true;
}

void CefBrowserInfo::WebContentsDestroyed() {
  CEF_REQUIRE_UIT();
  decltype(frames_) frames;
  CefRefPtr<CefFrameHostImpl> main;
  {
    base::AutoLock lock_scope(lock_);
    // Keep browser_ for the network destruction observer until BrowserDestroyed.
    is_closing_ = true;
    frames.swap(frames_);
    frame_ids_.clear();
    main = std::move(main_frame_);
  }
  for (auto& [id, info] : frames) {
    if (info.frame != main) {
      info.frame->Detach(/*keep_identity=*/false);
    }
  }
  // The old main frame can outlive its RenderFrameDeleted callback.
  if (main) {
    main->Detach(/*keep_identity=*/false);
  }
}

void CefBrowserInfo::BrowserDestroyed() {
  base::AutoLock lock_scope(lock_);

  // Always called after SetClosing and WebContentsDestroyed.
  DCHECK(is_closing_);
  DCHECK(frames_.empty());

  DCHECK(browser_);
  browser_ = nullptr;
}

CefRefPtr<CefFrameHostImpl> CefBrowserInfo::Activate(
    FrameInfo& info,
    content::RenderFrameHost* host) {
  lock_.AssertAcquired();
  info.state = State::kActive;
  info.frame->MaybeAttach(this, host);
  if (!info.frame->IsMain() || info.frame == main_frame_) {
    return nullptr;
  }
  return std::exchange(main_frame_, info.frame);
}

void CefBrowserInfo::MaybeCreateFrame(content::RenderFrameHost* host) {
  CEF_REQUIRE_UIT();
  if (CefBrowserInfoManager::IsExcludedFrameHost(host)) {
    return;
  }

  CefRefPtr<CefFrameHostImpl> displaced;
  {
    base::AutoLock lock_scope(lock_);
    const auto id = host->GetGlobalId();
    auto [it, created] = frames_.try_emplace(id);
    auto& info = it->second;
    if (created) {
      info.frame = new CefFrameHostImpl(this, host);
      frame_ids_.emplace(host->GetGlobalFrameToken(), id);
      browser_->request_context()->OnRenderFrameCreated(id, info.frame->IsMain());
    }
    // A pending navigation may create a renderer before it commits. Never
    // advertise that frame or change the active main frame prematurely.
    if (host->IsActive()) {
      displaced = Activate(info, host);
    }
  }
  if (displaced) {
    displaced->Detach(/*keep_identity=*/false);
  }
}

void CefBrowserInfo::FrameHostStateChanged(
    content::RenderFrameHost* host,
    content::RenderFrameHost::LifecycleState old_state,
    content::RenderFrameHost::LifecycleState new_state) {
  CEF_REQUIRE_UIT();
  using StateChange = content::RenderFrameHost::LifecycleState;
  CefRefPtr<CefFrameHostImpl> displaced;
  {
    base::AutoLock lock_scope(lock_);
    auto it = frames_.find(host->GetGlobalId());
    if (it == frames_.end()) {
      return;
    }
    if (new_state == StateChange::kActive) {
      // Includes prerender activation and restoring a cached document.
      displaced = Activate(it->second, host);
    } else if (old_state == StateChange::kActive) {
      it->second.state = State::kInactive;
    }
  }
  if (displaced) {
    displaced->Detach(/*keep_identity=*/false);
  }
}

void CefBrowserInfo::RemoveFrame(content::RenderFrameHost* host) {
  CEF_REQUIRE_UIT();
  CefRefPtr<CefFrameHostImpl> frame;
  bool keep_identity;
  {
    base::AutoLock lock_scope(lock_);
    const auto id = host->GetGlobalId();
    auto it = frames_.find(id);
    if (it == frames_.end()) {
      return;
    }
    frame = std::move(it->second.frame);
    keep_identity = frame == main_frame_;
    browser_->request_context()->OnRenderFrameDeleted(id, frame->IsMain());
    frame_ids_.erase(host->GetGlobalFrameToken());
    frames_.erase(it);
  }
  frame->Detach(keep_identity);
}

CefRefPtr<CefFrameHostImpl> CefBrowserInfo::GetMainFrame() {
  base::AutoLock lock_scope(lock_);
  // Early exit if called post-destruction.
  if (!browser_ || is_closing_) {
    return nullptr;
  }

  CHECK(main_frame_);
  return main_frame_;
}

CefRefPtr<CefFrameHostImpl> CefBrowserInfo::CreateTempSubFrame(
    const content::GlobalRenderFrameHostId& parent_global_id) {
  CefRefPtr<CefFrameHostImpl> parent = GetFrameForGlobalId(parent_global_id);
  if (!parent) {
    parent = GetMainFrame();
  }
  if (!parent) {
    return nullptr;
  }
  return new CefFrameHostImpl(this, parent->frame_token());
}

CefRefPtr<CefFrameHostImpl> CefBrowserInfo::GetFrameForHost(
    const content::RenderFrameHost* host,
    bool prefer_speculative) const {
  if (!host) {
    return nullptr;
  }

  return GetFrameForGlobalId(
      const_cast<content::RenderFrameHost*>(host)->GetGlobalId(),
      prefer_speculative);
}

CefRefPtr<CefFrameHostImpl> CefBrowserInfo::GetFrameForGlobalId(
    const content::GlobalRenderFrameHostId& global_id,
    bool prefer_speculative) const {
  if (!frame_util::IsValidGlobalId(global_id)) {
    return nullptr;
  }

  base::AutoLock lock_scope(lock_);

  const auto it = frames_.find(global_id);
  if (it == frames_.end()) {
    return nullptr;
  }
  const auto& info = it->second;
  if (info.state == State::kPending && !prefer_speculative &&
      info.frame->IsMain() && main_frame_) {
    return main_frame_;
  }
  return info.frame;
}

CefRefPtr<CefFrameHostImpl> CefBrowserInfo::GetFrameForGlobalToken(
    const content::GlobalRenderFrameHostToken& global_token) const {
  base::AutoLock lock_scope(lock_);
  const auto id = frame_ids_.find(global_token);
  if (id == frame_ids_.end()) {
    return nullptr;
  }
  const auto it = frames_.find(id->second);
  if (it == frames_.end() || it->second.state != State::kActive) {
    return nullptr;
  }
  return it->second.frame;
}

CefBrowserInfo::FrameHostList CefBrowserInfo::GetAllFrames() const {
  base::AutoLock lock_scope(lock_);
  FrameHostList frames;
  frames.reserve(frames_.size());
  for (const auto& [id, info] : frames_) {
    if (info.state == State::kActive) {
      frames.push_back(info.frame);
    }
  }
  return frames;
}

size_t CefBrowserInfo::GetFrameCount() const {
  base::AutoLock lock_scope(lock_);
  return std::ranges::count_if(frames_, [](const auto& entry) {
    return entry.second.state == State::kActive;
  });
}

CefBrowserInfo::NavigationLock::NavigationLock() : weak_ptr_factory_(this) {}

CefBrowserInfo::NavigationLock::~NavigationLock() {
  CEF_REQUIRE_UIT();
  if (pending_action_) {
    CEF_POST_TASK(CEF_UIT, std::move(pending_action_));
  }
}

scoped_refptr<CefBrowserInfo::NavigationLock>
CefBrowserInfo::CreateNavigationLock() {
  CEF_REQUIRE_UIT();
  scoped_refptr<NavigationLock> lock;
  if (!navigation_lock_) {
    lock = new NavigationLock();
    navigation_lock_ = lock->weak_ptr_factory_.GetWeakPtr();
  } else {
    lock = navigation_lock_.get();
  }
  return lock;
}

bool CefBrowserInfo::IsNavigationLocked(base::OnceClosure pending_action) {
  CEF_REQUIRE_UIT();
  if (navigation_lock_) {
    navigation_lock_->pending_action_ = std::move(pending_action);
    return true;
  }
  return false;
}
