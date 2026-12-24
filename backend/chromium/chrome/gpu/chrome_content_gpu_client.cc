// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/gpu/chrome_content_gpu_client.h"

#include "chrome/gpu/browser_exposed_gpu_interfaces.h"

ChromeContentGpuClient::ChromeContentGpuClient() = default;

ChromeContentGpuClient::~ChromeContentGpuClient() = default;

void ChromeContentGpuClient::ExposeInterfacesToBrowser(
    viz::GpuServiceImpl* gpu_service,
    const gpu::GpuPreferences& gpu_preferences,
    const gpu::GpuDriverBugWorkarounds& gpu_workarounds,
    mojo::BinderMap* binders) {
  // NOTE: Do not add binders directly within this method. Instead, modify the
  // definition of |ExposeChromeGpuInterfacesToBrowser()|, as this ensures
  // security review coverage.
  ExposeChromeGpuInterfacesToBrowser(this, gpu_service, gpu_preferences,
                                     gpu_workarounds, binders);
}
