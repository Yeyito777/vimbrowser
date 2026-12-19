// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/page_load_metrics/browser/page_load_metrics_embedder_base.h"

#include "base/feature_list.h"
#include "base/timer/timer.h"
#include "components/page_load_metrics/browser/page_load_tracker.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "services/network/public/cpp/features.h"
#include "third_party/blink/public/common/features.h"

namespace page_load_metrics {

PageLoadMetricsEmbedderBase::PageLoadMetricsEmbedderBase(
    content::WebContents* web_contents)
    : web_contents_(web_contents) {}

PageLoadMetricsEmbedderBase::~PageLoadMetricsEmbedderBase() = default;

void PageLoadMetricsEmbedderBase::RegisterObservers(
    PageLoadTracker* tracker,
    content::NavigationHandle* navigation_handle) {
  RegisterCommonObservers(tracker);
}

void PageLoadMetricsEmbedderBase::RegisterCommonObservers(
    PageLoadTracker* tracker) {
  // vimbrowser: no page-load UMA/UKM observers.
}

std::unique_ptr<base::OneShotTimer> PageLoadMetricsEmbedderBase::CreateTimer() {
  return std::make_unique<base::OneShotTimer>();
}

bool PageLoadMetricsEmbedderBase::HasWebUIConfig(const GURL& url) {
  return false;
}

bool PageLoadMetricsEmbedderBase::IsInternalWebUI(const GURL& url) {
  return true;
}

bool PageLoadMetricsEmbedderBase::ShouldObserveScheme(std::string_view scheme) {
  return false;
}

}  // namespace page_load_metrics
