// Copyright 2026 The vimbrowser Authors. All rights reserved.

#include "cef/libcef/browser/native/smooth_scroll.h"

#include <algorithm>
#include <cmath>

#include "content/browser/renderer_host/render_widget_host_impl.h"
#include "content/browser/renderer_host/render_widget_host_view_base.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/input/web_gesture_event.h"
#include "ui/compositor/compositor.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"

namespace {

constexpr int kSmoothScrollWebModifier = 1 << 28;
constexpr uint32_t kHintScrollTarget = 1u << 29;
constexpr uint32_t kScrollTargetElement = 1u << 30;
constexpr uint32_t kInstantScroll = 1u << 31;
constexpr uint32_t kTargetModifiers = kHintScrollTarget | kScrollTargetElement;

// Share of the remaining distance covered in 16 ms.
constexpr double kSmoothScrollFactor = 0.3;

blink::WebGestureEvent MakeGesture(blink::WebInputEvent::Type type) {
  return blink::WebGestureEvent(type, kSmoothScrollWebModifier,
                                base::TimeTicks::Now());
}

}  // namespace

CefSmoothScroll::CefSmoothScroll(content::WebContents* web_contents)
    : web_contents_(web_contents) {}

CefSmoothScroll::~CefSmoothScroll() {
  Abort();
}

void CefSmoothScroll::Scroll(const CefMouseEvent& event,
                             int delta_x,
                             int delta_y) {
  const int content_dx = -delta_x;
  const int content_dy = -delta_y;
  const bool instant = event.modifiers & kInstantScroll;
  if (instant ||
      (host_ && ((event_.modifiers ^ event.modifiers) & kTargetModifiers))) {
    Abort();
  }
  event_ = event;
  if (host_ && !HasTarget()) {
    Abort();
  }

  if (instant) {
    if ((content_dx || content_dy) &&
        SendBegin(static_cast<float>(-content_dx),
                  static_cast<float>(-content_dy))) {
      SendUpdate(content_dx, content_dy);
      SendEnd();
    }
    return;
  }

  remaining_x_ += content_dx;
  remaining_y_ += content_dy;
  if (host_) {
    return;
  }
  if (!SendBegin(static_cast<float>(-content_dx),
                 static_cast<float>(-content_dy))) {
    Abort();
    return;
  }
  auto* view = GetView();
  ObserveCompositor(view ? view->GetCompositor() : nullptr);
  last_tick_ = base::TimeTicks::Now();
  Tick(last_tick_);
}

void CefSmoothScroll::Abort() {
  ObserveCompositor(nullptr);
  host_ = nullptr;
  remaining_x_ = remaining_y_ = 0.0;
  subpixel_x_ = subpixel_y_ = 0.0;
}

void CefSmoothScroll::OnAnimationStep(base::TimeTicks timestamp) {
  Tick(timestamp.is_null() ? base::TimeTicks::Now() : timestamp);
}

void CefSmoothScroll::OnCompositingShuttingDown(ui::Compositor* compositor) {
  if (compositor == compositor_) {
    Abort();
  }
}

content::RenderWidgetHostViewBase* CefSmoothScroll::GetView() const {
  return static_cast<content::RenderWidgetHostViewBase*>(
      web_contents_->GetRenderWidgetHostView());
}

content::RenderWidgetHost* CefSmoothScroll::GetTarget() const {
  if (event_.modifiers & kHintScrollTarget) {
    auto* frame = web_contents_->GetFocusedFrame();
    if (auto* host = frame ? frame->GetRenderWidgetHost() : nullptr) {
      return host;
    }
  }
  auto* view = GetView();
  return view ? view->host() : nullptr;
}

bool CefSmoothScroll::SendBegin(float delta_x_hint, float delta_y_hint) {
  host_ = GetTarget();
  if (!host_) {
    return false;
  }
  auto event = MakeGesture(blink::WebInputEvent::Type::kGestureScrollBegin);
  event.data.scroll_begin.delta_x_hint = delta_x_hint;
  event.data.scroll_begin.delta_y_hint = delta_y_hint;
  event.data.scroll_begin.target_viewport =
      !(event_.modifiers & kScrollTargetElement);
  Send(event);
  return true;
}

void CefSmoothScroll::SendUpdate(int step_x, int step_y) {
  auto event = MakeGesture(blink::WebInputEvent::Type::kGestureScrollUpdate);
  event.data.scroll_update.delta_x = static_cast<float>(-step_x);
  event.data.scroll_update.delta_y = static_cast<float>(-step_y);
  Send(event);
}

void CefSmoothScroll::SendEnd() {
  auto event = MakeGesture(blink::WebInputEvent::Type::kGestureScrollEnd);
  Send(event);
  Abort();
}

void CefSmoothScroll::Send(blink::WebGestureEvent& event) {
  if (!host_) {
    return;
  }
  gfx::PointF position(event_.x, event_.y);
  if (event_.x < 0 || event_.y < 0) {
    auto* view = GetView();
    const gfx::Rect bounds = view ? view->GetViewBounds() : gfx::Rect();
    position.SetPoint(bounds.width() / 2.0f, bounds.height() / 2.0f);
  }
  event.SetSourceDevice(blink::WebGestureDevice::kTouchpad);
  event.SetPositionInWidget(position);
  host_->ForwardGestureEvent(event);
}

void CefSmoothScroll::ObserveCompositor(ui::Compositor* compositor) {
  if (compositor_ == compositor) {
    return;
  }
  if (compositor_ && compositor_->HasAnimationObserver(this)) {
    compositor_->RemoveAnimationObserver(this);
  }
  compositor_ = compositor;
  if (compositor_) {
    compositor_->AddAnimationObserver(this);
  }
}

void CefSmoothScroll::Tick(base::TimeTicks now) {
  if (!HasTarget()) {
    Abort();
    return;
  }
  const base::TimeDelta elapsed = now - last_tick_;
  last_tick_ = now;
  const double dt = std::max(1.0, elapsed.InMillisecondsF());
  const double factor = 1.0 - std::pow(1.0 - kSmoothScrollFactor, dt / 16.0);
  const double exact_x = remaining_x_ * factor;
  const double exact_y = remaining_y_ * factor;
  subpixel_x_ += exact_x;
  subpixel_y_ += exact_y;
  const int step_x = static_cast<int>(subpixel_x_);
  const int step_y = static_cast<int>(subpixel_y_);
  subpixel_x_ -= step_x;
  subpixel_y_ -= step_y;
  remaining_x_ -= exact_x;
  remaining_y_ -= exact_y;
  if (step_x || step_y) {
    SendUpdate(step_x, step_y);
  }
  if (std::abs(remaining_x_) < 0.01 && std::abs(remaining_y_) < 0.01) {
    SendEnd();
  }
}
