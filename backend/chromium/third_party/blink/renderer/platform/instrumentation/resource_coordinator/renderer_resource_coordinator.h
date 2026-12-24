// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_RESOURCE_COORDINATOR_RENDERER_RESOURCE_COORDINATOR_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_RESOURCE_COORDINATOR_RENDERER_RESOURCE_COORDINATOR_H_

#include "components/performance_manager/public/mojom/coordination_unit.mojom-blink.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/renderer/platform/platform_export.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"

namespace blink {

// Tells the browser's performance manager about this process. Lives as long as
// the process and is used on the main thread.
class PLATFORM_EXPORT RendererResourceCoordinator final {
  USING_FAST_MALLOC(RendererResourceCoordinator);

 public:
  RendererResourceCoordinator(const RendererResourceCoordinator&) = delete;
  RendererResourceCoordinator& operator=(const RendererResourceCoordinator&) =
      delete;

  // Only creates the instance if the instrumentation runtime feature is
  // enabled.
  static void MaybeInitialize();

  // Returns nullptr if there is no instance.
  static RendererResourceCoordinator* Get();

  // Notifies the browser that the main thread task load is low.
  // TODO(chrisha): Move this to a per-agent interface, and drive this off of
  // a signal from each agent scheduler when those exist.
  void SetMainThreadTaskLoadIsLow(bool main_thread_task_load_is_low);

  // Tell the browser which iframe element a frame is shown in. `id` and `src`
  // are the attributes of the element.
  void SetIframeAttributionData(const LocalFrameToken& frame_token,
                                const String& id,
                                const String& src);
  void OnRemoteIframeAttached(const LocalFrameToken& parent_frame_token,
                              const RemoteFrameToken& remote_frame_token,
                              const String& id,
                              const String& src);

 private:
  RendererResourceCoordinator();

  mojo::Remote<performance_manager::mojom::blink::ProcessCoordinationUnit>
      service_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_INSTRUMENTATION_RESOURCE_COORDINATOR_RENDERER_RESOURCE_COORDINATOR_H_
