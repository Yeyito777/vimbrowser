// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/predictors/lcp_critical_path_predictor/lcp_critical_path_predictor_host.h"

#include <utility>

#include "chrome/browser/predictors/resource_prefetch_predictor_tables.h"
#include "content/public/browser/render_frame_host.h"

namespace predictors {

LCPCriticalPathPredictorHost::LCPCriticalPathPredictorHost(
    content::RenderFrameHost& render_frame_host,
    mojo::PendingReceiver<blink::mojom::LCPCriticalPathPredictorHost> receiver)
    : content::DocumentService<blink::mojom::LCPCriticalPathPredictorHost>(
          render_frame_host,
          std::move(receiver)) {}

void LCPCriticalPathPredictorHost::Create(
    content::RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<blink::mojom::LCPCriticalPathPredictorHost>
        receiver) {
  // The object is bound to the lifetime of the |render_frame_host| and the mojo
  // connection. See DocumentService for details.
  new LCPCriticalPathPredictorHost(*render_frame_host, std::move(receiver));
}

LCPCriticalPathPredictorHost::~LCPCriticalPathPredictorHost() = default;

void LCPCriticalPathPredictorHost::OnLcpImageUpdated(
    const std::string& locator) {
  // The renderer does not report longer ones.
  if (locator.size() > ResourcePrefetchPredictorTables::kMaxStringLength) {
    ReportBadMessageAndDeleteThis("LCP element locator is too long");
    return;
  }
  if (auto* page = PagePrediction::ForLcpp(render_frame_host().GetPage())) {
    page->OnLcpImageUpdated(locator);
  }
}

}  // namespace predictors
