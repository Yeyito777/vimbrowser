// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PERFORMANCE_MANAGER_DECORATORS_HELPERS_PAGE_MIRRORED_STATE_HELPER_H_
#define CHROME_BROWSER_PERFORMANCE_MANAGER_DECORATORS_HELPERS_PAGE_MIRRORED_STATE_HELPER_H_

#include "chrome/browser/media/webrtc/media_stream_capture_indicator.h"

namespace performance_manager {

// Maintains PageNode::IsBeingMirrored(), so that a captured background tab
// keeps the priority of a visible one.
class PageMirroredStateHelper : public MediaStreamCaptureIndicator::Observer {
 public:
  PageMirroredStateHelper();
  ~PageMirroredStateHelper() override;
  PageMirroredStateHelper(const PageMirroredStateHelper&) = delete;
  PageMirroredStateHelper& operator=(const PageMirroredStateHelper&) = delete;

  // MediaStreamCaptureIndicator::Observer:
  void OnIsBeingMirroredChanged(content::WebContents* contents,
                                bool is_being_mirrored) override;
};

}  // namespace performance_manager

#endif  // CHROME_BROWSER_PERFORMANCE_MANAGER_DECORATORS_HELPERS_PAGE_MIRRORED_STATE_HELPER_H_
