// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TAB_SHARING_TAB_SHARING_UI_H_
#define CHROME_BROWSER_UI_TAB_SHARING_TAB_SHARING_UI_H_

#include <memory>

#include "chrome/browser/media/webrtc/media_stream_capture_indicator.h"

namespace content {
struct DesktopMediaID;
}

// Marks the tab in `media_id` as being captured for as long as the returned
// object lives, and stops the capture when that tab goes away.
std::unique_ptr<MediaStreamUI> CreateTabSharingUI(
    const content::DesktopMediaID& media_id);

#endif  // CHROME_BROWSER_UI_TAB_SHARING_TAB_SHARING_UI_H_
