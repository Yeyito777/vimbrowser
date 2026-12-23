// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/performance_manager/decorators/helpers/page_mirrored_state_helper.h"

#include "base/memory/weak_ptr.h"
#include "chrome/browser/media/webrtc/media_capture_devices_dispatcher.h"
#include "components/performance_manager/graph/page_node_impl.h"
#include "components/performance_manager/public/performance_manager.h"

namespace performance_manager {

PageMirroredStateHelper::PageMirroredStateHelper() {
  MediaCaptureDevicesDispatcher::GetInstance()
      ->GetMediaStreamCaptureIndicator()
      ->AddObserver(this);
}

PageMirroredStateHelper::~PageMirroredStateHelper() {
  MediaCaptureDevicesDispatcher::GetInstance()
      ->GetMediaStreamCaptureIndicator()
      ->RemoveObserver(this);
}

void PageMirroredStateHelper::OnIsBeingMirroredChanged(
    content::WebContents* contents,
    bool is_being_mirrored) {
  // The node may already be gone when capture stops because the WebContents is
  // being destroyed.
  if (base::WeakPtr<PageNode> page_node =
          PerformanceManager::GetPrimaryPageNodeForWebContents(contents)) {
    PageNodeImpl::FromNode(page_node.get())
        ->SetIsBeingMirrored(is_being_mirrored);
  }
}

}  // namespace performance_manager
