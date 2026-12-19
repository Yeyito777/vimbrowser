// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"

// vimbrowser: Chrome-style browser windows are never created; the embedder
// (CEF client) owns every window and tab. Callers that check the creation
// status first bail out; the rest get nullptr.

BrowserWindowInterface* CreateBrowserWindow(
    BrowserWindowCreateParams create_params) {
  return nullptr;
}

void CreateBrowserWindow(
    BrowserWindowCreateParams create_params,
    base::OnceCallback<void(BrowserWindowInterface*)> callback) {
  // Keep the asynchronous behavior callers expect.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(std::move(callback), nullptr));
}

BrowserWindowInterface::CreationStatus GetBrowserWindowCreationStatusForProfile(
    Profile& profile) {
  return BrowserWindowInterface::CreationStatus::kErrorProfileUnsuitable;
}
