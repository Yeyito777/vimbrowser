// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/metrics/metrics_memory_details.h"

#include <stddef.h>

#include <vector>

#include "base/location.h"
#include "base/metrics/histogram_macros.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "build/build_config.h"
#include "chrome/browser/site_isolation/site_details.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/page.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_iterator.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/content_constants.h"
#include "content/public/common/process_type.h"

namespace {

void CountRenderProcessHosts(size_t* initialized_and_not_dead, size_t* all) {
  *initialized_and_not_dead = *all = 0;

  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  for (auto iter = content::RenderProcessHost::AllHostsIterator();
       !iter.IsAtEnd(); iter.Advance()) {
    content::RenderProcessHost& render_process_host = *iter.GetCurrentValue();
    ++*all;
    if (render_process_host.IsInitializedAndNotDead())
      ++*initialized_and_not_dead;
  }
}

}  // namespace

MetricsMemoryDetails::MetricsMemoryDetails(base::OnceClosure callback)
    : callback_(std::move(callback)) {}

MetricsMemoryDetails::~MetricsMemoryDetails() = default;

void MetricsMemoryDetails::OnDetailsAvailable() {
  UpdateHistograms();
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, std::move(callback_));
}

void MetricsMemoryDetails::UpdateHistograms() {
  // Reports a set of memory metrics to UMA.

  const ProcessData& browser = *ChromeBrowser();
  for (auto& process : browser.processes) {
    if (process.process_type == content::PROCESS_TYPE_RENDERER) {
      ProcessMemoryInformation::RendererProcessType renderer_type =
          process.renderer_type;
      switch (renderer_type) {
        case ProcessMemoryInformation::RENDERER_EXTENSION:
        case ProcessMemoryInformation::RENDERER_CHROME:
          continue;
        case ProcessMemoryInformation::RENDERER_UNKNOWN:
          NOTREACHED() << "Unknown renderer process type.";
        case ProcessMemoryInformation::RENDERER_NORMAL:
        default:
          continue;
      }
    }
  }

  size_t initialized_and_not_dead_rphs;
  size_t all_rphs;
  CountRenderProcessHosts(&initialized_and_not_dead_rphs, &all_rphs);
}
