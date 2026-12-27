// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_APP_SHIM_REMOTE_COCOA_POPUP_WINDOW_MAC_H_
#define CONTENT_APP_SHIM_REMOTE_COCOA_POPUP_WINDOW_MAC_H_

#include "content/public/common/widget_type.h"
#include "ui/gfx/geometry/rect.h"

@class NSView;
@class NSWindow;
@class RenderWidgetHostViewCocoa;

namespace remote_cocoa {

// Helper class for RHWVMacs that are initialized using InitAsPopup. Note that
// this refers to UI that creates its own NSWindow, and does not refer to JS
// initiated popups. This can be tested using <input type="datetime-local">.
class PopupWindowMac {
 public:
  // The popup closes on a click outside of it, except for a left click in
  // `page_view`, if there is one: that page closes the popup itself.
  PopupWindowMac(const gfx::Rect& content_rect,
                 RenderWidgetHostViewCocoa* cocoa_view,
                 NSView* page_view);

  PopupWindowMac(const PopupWindowMac&) = delete;
  PopupWindowMac& operator=(const PopupWindowMac&) = delete;

  ~PopupWindowMac();

  NSWindow* window() { return popup_window_; }

 private:
  NSWindow* __strong popup_window_;

  RenderWidgetHostViewCocoa* __weak cocoa_view_;
};

}  // namespace remote_cocoa

#endif  // CONTENT_APP_SHIM_REMOTE_COCOA_POPUP_WINDOW_MAC_H_
