// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_GPU_CHROME_CONTENT_GPU_CLIENT_H_
#define CHROME_GPU_CHROME_CONTENT_GPU_CLIENT_H_

#include <memory>

#include "base/task/single_thread_task_runner.h"
#include "content/public/gpu/content_gpu_client.h"

class ChromeContentGpuClient : public content::ContentGpuClient {
 public:
  ChromeContentGpuClient();

  ChromeContentGpuClient(const ChromeContentGpuClient&) = delete;
  ChromeContentGpuClient& operator=(const ChromeContentGpuClient&) = delete;

  ~ChromeContentGpuClient() override;

  // content::ContentGpuClient:
  void ExposeInterfacesToBrowser(
      viz::GpuServiceImpl* gpu_service,
      const gpu::GpuPreferences& gpu_preferences,
      const gpu::GpuDriverBugWorkarounds& gpu_workarounds,
      mojo::BinderMap* binders) override;
  void PostCompositorThreadCreated(
      base::SingleThreadTaskRunner* task_runner) override;
};

#endif  // CHROME_GPU_CHROME_CONTENT_GPU_CLIENT_H_
