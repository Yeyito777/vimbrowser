// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/gpu/chrome_browser_main_extra_parts_gpu.h"

#include "base/check.h"
#include "content/public/browser/gpu_data_manager.h"

ChromeBrowserMainExtraPartsGpu::ChromeBrowserMainExtraPartsGpu() = default;

ChromeBrowserMainExtraPartsGpu::~ChromeBrowserMainExtraPartsGpu() = default;

void ChromeBrowserMainExtraPartsGpu::PreCreateThreads() {
  // This should be the first time to get an instance of GpuDataManager.
  // This is where it's initialized.
  // 1) Need to initialize in-process GpuDataManager before creating threads.
  // It's unsafe to append the gpu command line switches to the global
  // CommandLine::ForCurrentProcess object after threads are created.
  // 2) Must be after other parts' PreCreateThreads to pick up chrome://flags.
  DCHECK(!content::GpuDataManager::Initialized());
  content::GpuDataManager::GetInstance();
}
