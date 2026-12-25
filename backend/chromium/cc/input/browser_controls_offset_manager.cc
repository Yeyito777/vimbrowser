// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cc/input/browser_controls_offset_manager.h"

#include <algorithm>

#include "base/check_op.h"
#include "cc/trees/layer_tree_host_impl.h"
#include "ui/gfx/animation/tween.h"

namespace cc {
namespace {
// This constant was chosen empirically for its visually pleasant behavior.
constexpr base::TimeDelta kShowHideMaxDuration = base::Milliseconds(200);
}  // namespace

BrowserControlsOffsetManager::BrowserControlsOffsetManager(
    LayerTreeHostImpl* host_impl)
    : host_impl_(host_impl) {}

BrowserControlsOffsetManager::~BrowserControlsOffsetManager() = default;

float BrowserControlsOffsetManager::ControlsTopOffset() const {
  return ContentTopOffset() - TopControlsHeight();
}

float BrowserControlsOffsetManager::ContentTopOffset() const {
  return TopControlsHeight() > 0 ? TopControlsShownRatio() * TopControlsHeight()
                                 : 0.0f;
}

float BrowserControlsOffsetManager::TopControlsShownRatio() const {
  return host_impl_->CurrentTopControlsShownRatio();
}

float BrowserControlsOffsetManager::TopControlsHeight() const {
  return host_impl_->TopControlsHeight();
}

void BrowserControlsOffsetManager::OnTopControlsHeightChanged(
    float old_height) {
  // If the controls were fully shown or hidden, they stay so. Otherwise the
  // visible height remains the same.
  const float old_ratio = TopControlsShownRatio();
  float new_ratio = old_ratio;
  if (old_ratio != 1.f && old_ratio != 0.f && TopControlsHeight()) {
    new_ratio = old_ratio * old_height / TopControlsHeight();
  }
  host_impl_->SetCurrentTopControlsShownRatio(new_ratio);
}

void BrowserControlsOffsetManager::ScrollBegin() {
  if (pinch_gesture_active_)
    return;

  // If an animation to show the controls is in progress, re-order the
  // animation to start after the scroll completes.  This ensures that the
  // user doesn't accidentally hide the controls with a gesture that would not
  // normally be enough to hide them.
  show_controls_when_scroll_completes_ =
      animation_.Direction() == AnimationDirection::kShowingControls;

  ResetAnimations();
  ResetBaseline();
}

gfx::Vector2dF BrowserControlsOffsetManager::ScrollBy(
    const gfx::Vector2dF& pending_delta) {
  if (!TopControlsHeight() || pinch_gesture_active_) {
    return pending_delta;
  }

  accumulated_scroll_delta_ += pending_delta.y();

  float old_top_offset = ContentTopOffset();
  float shown_ratio =
      std::clamp((baseline_top_content_offset_ - accumulated_scroll_delta_) /
                     TopControlsHeight(),
                 0.f, 1.f);
  host_impl_->SetCurrentTopControlsShownRatio(shown_ratio);

  // If the controls are fully visible, treat the current position as the
  // new baseline even if the gesture didn't end.
  if (TopControlsShownRatio() == 1.f) {
    ResetBaseline();
    // Once the controls are fully visible, then any cancelled animation to show
    // them isn't relevant; the user definitely sees the controls and can decide
    // if they'd like to keep them.
    show_controls_when_scroll_completes_ = false;
  }

  ResetAnimations();

  // If the controls are not yet fully visible and the user is scrolling up
  // from the top of the page, prevent any overscroll since that can trigger
  // page refresh before the controls are fully visible.
  if (shown_ratio < 1.f && pending_delta.y() < 0.f &&
      host_impl_->ViewportScrollOffset().y() == 0.f) {
    return gfx::Vector2dF();
  }

  // applied_delta will negate any scroll on the content if the top browser
  // controls are showing in favor of hiding the controls and resizing the
  // content.
  gfx::Vector2dF applied_delta(0.f, old_top_offset - ContentTopOffset());
  return pending_delta - applied_delta;
}

void BrowserControlsOffsetManager::ScrollEnd() {
  if (pinch_gesture_active_)
    return;

  // See if we should animate the top bar in, in case the scroll interrupted an
  // animation that showed it.
  if (show_controls_when_scroll_completes_ && TopControlsShownRatio() != 1.f) {
    SetupAnimation(AnimationDirection::kShowingControls);
    return;
  }

  StartAnimationIfNecessary();
}

void BrowserControlsOffsetManager::PinchBegin() {
  DCHECK(!pinch_gesture_active_);
  pinch_gesture_active_ = true;
  StartAnimationIfNecessary();
}

void BrowserControlsOffsetManager::PinchEnd() {
  DCHECK(pinch_gesture_active_);
  // Pinch{Begin,End} will always occur within the scope of Scroll{Begin,End},
  // so return to a state expected by the remaining scroll sequence.
  pinch_gesture_active_ = false;
  ScrollBegin();
}

gfx::Vector2dF BrowserControlsOffsetManager::Animate(
    base::TimeTicks monotonic_time) {
  if (!HasAnimation() || !host_impl_->HaveRootScrollNode()) {
    return gfx::Vector2dF();
  }

  float old_top_offset = ContentTopOffset();
  host_impl_->SetCurrentTopControlsShownRatio(animation_.Tick(monotonic_time));
  return gfx::Vector2dF(0.f, ContentTopOffset() - old_top_offset);
}

void BrowserControlsOffsetManager::ResetAnimations() {
  animation_.Reset();
}

void BrowserControlsOffsetManager::SetupAnimation(
    AnimationDirection direction) {
  DCHECK_NE(AnimationDirection::kNoAnimation, direction);

  if (animation_.Direction() == direction) {
    return;
  }

  if (!TopControlsHeight()) {
    host_impl_->SetCurrentTopControlsShownRatio(
        direction == AnimationDirection::kHidingControls ? 0.f : 1.f);
    return;
  }

  animation_.Initialize(direction, TopControlsShownRatio());
  host_impl_->DidChangeBrowserControlsPosition();
}

void BrowserControlsOffsetManager::StartAnimationIfNecessary() {
  const float ratio = TopControlsShownRatio();
  if (ratio == 0.f || ratio == 1.f) {
    return;
  }
  SetupAnimation(ratio >= 0.5f ? AnimationDirection::kShowingControls
                               : AnimationDirection::kHidingControls);
}

void BrowserControlsOffsetManager::ResetBaseline() {
  accumulated_scroll_delta_ = 0.f;
  baseline_top_content_offset_ = ContentTopOffset();
}

double BrowserControlsOffsetManager::PredictViewportBoundsDelta(
    double current_bounds_delta,
    gfx::Vector2dF scroll_distance) {
  double adjustment = current_bounds_delta;
  if (scroll_distance.y() > 0 && adjustment > 0) {
    // We're scrolling down and started to hide controls. Let's assume they're
    // going to be fully hidden by the end of the fling.
    if (TopControlsShownRatio() < 1) {
      adjustment += ContentTopOffset();
    }
  }
  if (scroll_distance.y() < 0 && adjustment < 0) {
    // We're scrolling up and started to show controls. Let's assume they're
    // going to be fully shown by the end of the fling.
    if (TopControlsShownRatio() > 0) {
      adjustment -= TopControlsHeight() - ContentTopOffset();
    }
  }
  return adjustment;
}

// class Animation

void BrowserControlsOffsetManager::Animation::Initialize(
    AnimationDirection direction,
    float start_value) {
  direction_ = direction;
  start_value_ = start_value;
  start_time_.reset();
}

float BrowserControlsOffsetManager::Animation::Tick(
    base::TimeTicks monotonic_time) {
  DCHECK(IsInitialized());

  if (!start_time_) {
    start_time_ = monotonic_time;
  }

  // The stop value lies outside [0, 1] so that the animation is faster if the
  // start value is closer to its end.
  const bool showing = direction_ == AnimationDirection::kShowingControls;
  const float value = gfx::Tween::ClampedFloatValueBetween(
      monotonic_time, *start_time_, start_value_,
      *start_time_ + kShowHideMaxDuration,
      start_value_ + (showing ? 1.f : -1.f));

  if (showing ? value >= 1.f : value <= 0.f) {
    Reset();
    return showing ? 1.f : 0.f;
  }
  return value;
}

void BrowserControlsOffsetManager::Animation::Reset() {
  direction_ = AnimationDirection::kNoAnimation;
  start_time_.reset();
  start_value_ = 0.f;
}

}  // namespace cc
