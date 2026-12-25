// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/performance_manager/public/v8_memory/web_memory.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/check.h"
#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "components/performance_manager/public/graph/frame_node.h"
#include "components/performance_manager/public/graph/process_node.h"
#include "components/performance_manager/public/render_frame_host_proxy.h"
#include "components/performance_manager/public/v8_memory/v8_detailed_memory.h"
#include "components/performance_manager/v8_memory/web_memory_aggregator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/common/content_switches.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace performance_manager {

namespace v8_memory {

namespace {

mojom::WebMemoryMeasurementPtr BuildMemoryUsageResult(
    const blink::LocalFrameToken& frame_token,
    const ProcessNode* process_node) {
  const auto& frame_nodes = process_node->GetFrameNodes();
  const auto it =
      std::ranges::find(frame_nodes, frame_token, &FrameNode::GetFrameToken);

  if (it == frame_nodes.end()) {
    // The frame no longer exists.
    return mojom::WebMemoryMeasurement::New();
  }
  return WebMemoryAggregator(*it).AggregateMeasureMemoryResult();
}

// Repeats the checks in the performance.measureUserAgentSpecificMemory spec
// (see the comments on WebMeasureMemory for the link and version). They are
// performed first on the renderer side but repeated here to guard against a
// compromised renderer invoking the API without them.
bool IsMeasureMemoryAllowed(const FrameNode* frame) {
  // TODO(crbug.com/40132061): The frame may have navigated since it sent the
  // measureMemory request. We could return true if the new document is allowed
  // to measure memory, but the actual document that sent the request is not.
  // If that happens the DocumentCoordinationUnit mojo interface is reset so
  // the measurement result will be thrown away, so this is not a security
  // issue, but it does mean doing extra work.
  content::RenderFrameHost* rfh = frame->GetRenderFrameHostProxy().Get();
  if (rfh->GetWebExposedIsolationLevel() !=
      content::WebExposedIsolationLevel::kNotIsolated) {
    return true;
  }
  return base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kDisableWebSecurity);
}

}  // anonymous namespace

void WebMeasureMemory(
    const FrameNode* frame_node,
    mojom::WebMemoryMeasurement::Mode mode,
    base::OnceCallback<void(mojom::WebMemoryMeasurementPtr)> result_callback,
    mojo::ReportBadMessageCallback bad_message_callback) {
  DCHECK(frame_node);

  // Validate that |frame_node| is allowed to measure memory, then start the
  // measurement.
  if (!IsMeasureMemoryAllowed(frame_node)) {
    std::move(bad_message_callback)
        .Run("Requesting frame must be cross-origin isolated.");
    return;
  }

  const ProcessNode* process_node = frame_node->GetProcessNode();
  MeasureV8Memory(
      process_node, mode,
      base::BindOnce(
          [](const blink::LocalFrameToken& frame_token,
             const ProcessNode* process_node,
             base::OnceCallback<void(mojom::WebMemoryMeasurementPtr)>
                 result_callback) {
            std::move(result_callback)
                .Run(BuildMemoryUsageResult(frame_token, process_node));
          },
          // Unretained is safe because the callback is dropped with the node.
          frame_node->GetFrameToken(), base::Unretained(process_node),
          std::move(result_callback)));
}

}  // namespace v8_memory

}  // namespace performance_manager
