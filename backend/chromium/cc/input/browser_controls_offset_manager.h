// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_INPUT_BROWSER_CONTROLS_OFFSET_MANAGER_H_
#define CC_INPUT_BROWSER_CONTROLS_OFFSET_MANAGER_H_

#include <optional>

#include "base/memory/raw_ptr.h"
#include "base/time/time.h"
#include "cc/cc_export.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace cc {

class LayerTreeHostImpl;

// Manages the position of the top controls as the page scrolls. No embedder
// has top controls: their height is 0 unless DevTools emulates a difference
// between the small and the large viewport height.
class CC_EXPORT BrowserControlsOffsetManager {
 public:
  explicit BrowserControlsOffsetManager(LayerTreeHostImpl* host_impl);
  BrowserControlsOffsetManager(const BrowserControlsOffsetManager&) = delete;
  BrowserControlsOffsetManager& operator=(const BrowserControlsOffsetManager&) =
      delete;
  ~BrowserControlsOffsetManager();

  // The offset from the window top to the top edge of the controls. Runs from 0
  // (controls fully shown) to negative values (down is positive).
  float ControlsTopOffset() const;

  // The amount of offset of the web content area. Same as the current shown
  // height of the browser controls.
  float ContentTopOffset() const;

  float TopControlsShownRatio() const;
  float TopControlsHeight() const;

  bool HasAnimation() const { return animation_.IsInitialized(); }

  void OnTopControlsHeightChanged(float old_height);

  void ScrollBegin();
  gfx::Vector2dF ScrollBy(const gfx::Vector2dF& pending_delta);
  void ScrollEnd();

  // The caller should ensure that |Pinch{Begin,End}| are called within
  // the scope of |Scroll{Begin,End}|.
  void PinchBegin();
  void PinchEnd();

  gfx::Vector2dF Animate(base::TimeTicks monotonic_time);

  // Predict what the outer viewport container bounds delta will be as browser
  // controls are shown or hidden during a scroll gesture before the Blink
  // WebView is resized to reflect the new state.
  double PredictViewportBoundsDelta(double current_bounds_delta,
                                    gfx::Vector2dF scroll_distance);

  void ResetAnimations();

 private:
  enum class AnimationDirection {
    kNoAnimation,
    kShowingControls,
    kHidingControls
  };

  // Holds and manages the state of the controls animation.
  class Animation {
   public:
    // Whether the animation is initialized with a direction and start and stop
    // values.
    bool IsInitialized() const {
      return direction_ != AnimationDirection::kNoAnimation;
    }
    AnimationDirection Direction() const { return direction_; }
    void Initialize(AnimationDirection direction, float start_value);
    // Returns the animated value for the given monotonic time tick. The
    // animation must be initialized.
    float Tick(base::TimeTicks monotonic_time);
    void Reset();

   private:
    AnimationDirection direction_ = AnimationDirection::kNoAnimation;
    // Set by the first tick.
    std::optional<base::TimeTicks> start_time_;
    float start_value_ = 0.f;
  };

  void SetupAnimation(AnimationDirection direction);
  void StartAnimationIfNecessary();
  void ResetBaseline();

  // Owns this.
  const raw_ptr<LayerTreeHostImpl> host_impl_;

  // Accumulated scroll delta since last baseline reset
  float accumulated_scroll_delta_ = 0.f;

  // Content offset when last baseline reset occurred.
  float baseline_top_content_offset_ = 0.f;

  bool pinch_gesture_active_ = false;

  // Should ScrollEnd() animate the controls into view? If we have started, but
  // not yet completed an animation to show the controls when the scroll starts,
  // then we reorder the animation until after the scroll.
  bool show_controls_when_scroll_completes_ = false;

  Animation animation_;
};

}  // namespace cc

#endif  // CC_INPUT_BROWSER_CONTROLS_OFFSET_MANAGER_H_
