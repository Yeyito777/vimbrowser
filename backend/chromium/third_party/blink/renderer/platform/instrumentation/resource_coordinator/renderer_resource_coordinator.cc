// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/instrumentation/resource_coordinator/renderer_resource_coordinator.h"

#include "base/check.h"
#include "third_party/blink/public/common/thread_safe_browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/platform.h"
#include "third_party/blink/renderer/platform/runtime_enabled_features.h"
#include "third_party/blink/renderer/platform/wtf/wtf.h"

namespace blink {

namespace {

RendererResourceCoordinator* g_renderer_resource_coordinator = nullptr;

}  // namespace

// static
void RendererResourceCoordinator::MaybeInitialize() {
  if (!RuntimeEnabledFeatures::PerformanceManagerInstrumentationEnabled()) {
    return;
  }
  DCHECK(IsMainThread());
  g_renderer_resource_coordinator = new RendererResourceCoordinator();
}

// static
RendererResourceCoordinator* RendererResourceCoordinator::Get() {
  return g_renderer_resource_coordinator;
}

RendererResourceCoordinator::RendererResourceCoordinator() {
  Platform::Current()->GetBrowserInterfaceBroker()->GetInterface(
      service_.BindNewPipeAndPassReceiver());
}

void RendererResourceCoordinator::SetMainThreadTaskLoadIsLow(
    bool main_thread_task_load_is_low) {
  service_->SetMainThreadTaskLoadIsLow(main_thread_task_load_is_low);
}

void RendererResourceCoordinator::SetIframeAttributionData(
    const LocalFrameToken& frame_token,
    const String& id,
    const String& src) {
  service_->SetIframeAttributionData(
      frame_token,
      performance_manager::mojom::blink::IframeAttributionData::New(id, src));
}

void RendererResourceCoordinator::OnRemoteIframeAttached(
    const LocalFrameToken& parent_frame_token,
    const RemoteFrameToken& remote_frame_token,
    const String& id,
    const String& src) {
  service_->OnRemoteIframeAttached(
      parent_frame_token, remote_frame_token,
      performance_manager::mojom::blink::IframeAttributionData::New(id, src));
}

}  // namespace blink
