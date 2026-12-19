// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/frame/browser_frame_view_linux.h"

#include "chrome/browser/ui/views/frame/browser_view.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/linux/linux_ui.h"

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// vimbrowser: gutted (BrowserFrameViewLinux::BrowserFrameViewLinux is never constructed).

BrowserFrameViewLinux::~BrowserFrameViewLinux() {
  NOTREACHED();
}

gfx::Insets BrowserFrameViewLinux::RestoredMirroredFrameBorderInsets() const {
  return {};
}

gfx::Insets BrowserFrameViewLinux::GetInputInsets() const {
  return {};
}

SkRRect BrowserFrameViewLinux::GetRestoredClipRegion() const {
  return {};
}

// static
gfx::ShadowValues BrowserFrameViewLinux::GetShadowValues(bool active) {
  return {};
}

void BrowserFrameViewLinux::PaintRestoredFrameBorder(
    gfx::Canvas* canvas) const {}

void BrowserFrameViewLinux::GetWindowMask(const gfx::Size& size,
                                          SkPath* window_mask) {}

bool BrowserFrameViewLinux::ShouldDrawRestoredFrameShadow() const {
  return {};
}

void BrowserFrameViewLinux::OnWindowButtonOrderingChange() {}

int BrowserFrameViewLinux::NonClientHitTest(const gfx::Point& point) {
  return {};
}

float BrowserFrameViewLinux::GetRestoredCornerRadiusDip() const {
  return {};
}

int BrowserFrameViewLinux::GetTranslucentTopAreaHeight() const {
  return {};
}

BrowserLayoutParams BrowserFrameViewLinux::GetBrowserLayoutParams() const {
  return {};
}

bool BrowserFrameViewLinux::CaptionButtonsOnLeadingEdge() const {
  return {};
}

bool BrowserFrameViewLinux::CaptionButtonsOnTrailingEdge() const {
  return {};
}

BrowserFrameViewLinux::BoundsAndMargins
BrowserFrameViewLinux::GetCaptionButtonBounds() const {
  return {};
}

gfx::RoundedCornersF BrowserFrameViewLinux::GetWindowRoundedCorners() const {
  return {};
}

BEGIN_METADATA(BrowserFrameViewLinux)
END_METADATA

