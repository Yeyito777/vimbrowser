// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/frame/browser_controls.h"

#include <algorithm>

#include "third_party/blink/renderer/core/page/chrome_client.h"
#include "third_party/blink/renderer/core/page/page.h"

namespace blink {

BrowserControls::BrowserControls(Page& page) : page_(&page) {}

void BrowserControls::Trace(Visitor* visitor) const {
  visitor->Trace(page_);
}

void BrowserControls::SetTopHeight(float height) {
  if (top_height_ == height) {
    return;
  }

  top_height_ = height;
  page_->GetChromeClient().DidUpdateBrowserControls();
}

void BrowserControls::SetShownRatio(float ratio) {
  // The ratio can be > 1 after the height changes, so it isn't clamped there.
  ratio = std::max(0.f, ratio);
  if (top_shown_ratio_ == ratio) {
    return;
  }

  top_shown_ratio_ = ratio;
  page_->GetChromeClient().DidUpdateBrowserControls();
}

}  // namespace blink
