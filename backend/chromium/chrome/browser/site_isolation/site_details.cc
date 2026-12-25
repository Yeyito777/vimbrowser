// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/site_isolation/site_details.h"

#include "base/metrics/histogram_functions.h"
#include "base/metrics/histogram_macros.h"
#include "base/trace_event/trace_event.h"
#include "base/tracing/protos/chrome_track_event.pbzero.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/page.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/site_isolation_policy.h"
#include "url/origin.h"

using content::BrowserThread;
using content::RenderFrameHost;

namespace {
}  // namespace

BrowsingInstanceInfo::BrowsingInstanceInfo() = default;
BrowsingInstanceInfo::BrowsingInstanceInfo(const BrowsingInstanceInfo& other) =
    default;
BrowsingInstanceInfo::~BrowsingInstanceInfo() = default;

SiteData::SiteData() = default;
SiteData::SiteData(const SiteData& other) = default;
SiteData::~SiteData() = default;

int SiteDetails::EstimateOriginAgentClusterOverhead(const SiteData& site_data) {
  if (!content::SiteIsolationPolicy::
          IsProcessIsolationForOriginAgentClusterEnabled()) {
    return 0;
  }

  DCHECK_CURRENTLY_ON(BrowserThread::UI);

  int oac_overhead = 0;
  // We only want to call GetOacOverhead() once per BrowsingInstance, so only
  // call it using the primary SiteInstance.
  for (auto& entry : site_data.browsing_instances)
    oac_overhead += entry.first->EstimateOriginAgentClusterOverheadForMetrics();

  return oac_overhead;
}

void SiteDetails::UpdateHistograms(
    const BrowserContextSiteDataMap& site_data_map,
    size_t live_process_count) {
  if (!content::SiteIsolationPolicy::
          IsProcessIsolationForOriginAgentClusterEnabled()) {
    return;
  }
}
