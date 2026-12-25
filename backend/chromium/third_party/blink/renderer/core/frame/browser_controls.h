// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_BROWSER_CONTROLS_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_BROWSER_CONTROLS_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"

namespace blink {
class Page;

// The height and position of the top controls, which hide while the page
// scrolls down. The browser has none; DevTools can emulate the height
// (Emulation.setSmallViewportHeightDifferenceOverride). The scrolling itself
// is done by cc::BrowserControlsOffsetManager.
class CORE_EXPORT BrowserControls final
    : public GarbageCollected<BrowserControls> {
 public:
  explicit BrowserControls(Page&);

  void Trace(Visitor*) const;

  // The amount that the controls are currently shown.
  float ContentOffset() const { return top_shown_ratio_ * top_height_; }

  float TopHeight() const { return top_height_; }
  void SetTopHeight(float height);

  float TopShownRatio() const { return top_shown_ratio_; }
  void SetShownRatio(float ratio);

 private:
  Member<Page> page_;

  float top_height_ = 0;

  // The shown amount (normalized from 0 to 1) since the last compositor commit.
  // The compositor updates it at the beginning of a frame if it has scrolled
  // the controls since the last commit. This value is reflected in the web
  // layer tree and is synced with the compositor during the commit.
  float top_shown_ratio_ = 0;
};
}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_BROWSER_CONTROLS_H_
