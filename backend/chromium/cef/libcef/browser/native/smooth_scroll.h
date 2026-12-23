// Copyright 2026 The vimbrowser Authors. All rights reserved.

#ifndef CEF_LIBCEF_BROWSER_NATIVE_SMOOTH_SCROLL_H_
#define CEF_LIBCEF_BROWSER_NATIVE_SMOOTH_SCROLL_H_
#pragma once

#include "base/memory/raw_ptr.h"
#include "base/time/time.h"
#include "cef/include/internal/cef_types_wrappers.h"
#include "ui/compositor/compositor_animation_observer.h"

namespace blink {
class WebGestureEvent;
}

namespace content {
class RenderWidgetHost;
class RenderWidgetHostViewBase;
class WebContents;
}  // namespace content

namespace ui {
class Compositor;
}

// Eases injected wheel deltas into touchpad scroll gestures, one step per
// compositor frame. The web contents must outlive this object.
class CefSmoothScroll final : public ui::CompositorAnimationObserver {
 public:
  explicit CefSmoothScroll(content::WebContents* web_contents);
  CefSmoothScroll(const CefSmoothScroll&) = delete;
  CefSmoothScroll& operator=(const CefSmoothScroll&) = delete;
  ~CefSmoothScroll() override;

  // Add to the running gesture, or start one. An event with another target
  // replaces it.
  void Scroll(const CefMouseEvent& event, int delta_x, int delta_y);
  void Abort();

 private:
  // ui::CompositorAnimationObserver methods:
  void OnAnimationStep(base::TimeTicks timestamp) override;
  void OnCompositingShuttingDown(ui::Compositor* compositor) override;

  content::RenderWidgetHostViewBase* GetView() const;
  content::RenderWidgetHost* GetTarget() const;
  bool HasTarget() const { return host_ && host_ == GetTarget(); }

  bool SendBegin(float delta_x_hint, float delta_y_hint);
  void SendUpdate(int step_x, int step_y);
  void SendEnd();
  void Send(blink::WebGestureEvent& event);

  void ObserveCompositor(ui::Compositor* compositor);
  void Tick(base::TimeTicks now);

  const raw_ptr<content::WebContents> web_contents_;

  // The host that received the start of the gesture. Null while idle.
  raw_ptr<content::RenderWidgetHost> host_ = nullptr;
  raw_ptr<ui::Compositor> compositor_ = nullptr;
  CefMouseEvent event_ = {};
  // Distance left to scroll, and the fraction of a pixel not sent yet.
  double remaining_x_ = 0.0;
  double remaining_y_ = 0.0;
  double subpixel_x_ = 0.0;
  double subpixel_y_ = 0.0;
  base::TimeTicks last_tick_;
};

#endif  // CEF_LIBCEF_BROWSER_NATIVE_SMOOTH_SCROLL_H_
