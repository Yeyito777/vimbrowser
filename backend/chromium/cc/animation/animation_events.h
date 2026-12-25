// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_ANIMATION_ANIMATION_EVENTS_H_
#define CC_ANIMATION_ANIMATION_EVENTS_H_

#include <memory>
#include <vector>

#include "base/time/time.h"
#include "cc/animation/animation_export.h"
#include "cc/trees/mutator_host.h"
#include "ui/gfx/animation/keyframe/animation_curve.h"

namespace cc {

struct CC_ANIMATION_EXPORT AnimationPlaybackEvent {
  enum class Type { kStarted, kFinished, kAborted, kTakeOver };

  typedef size_t KeyframeEffectId;
  struct UniqueKeyframeModelId {
    int timeline_id;
    int animation_id;
    int model_id;
  };

  AnimationPlaybackEvent(Type type,
                         UniqueKeyframeModelId uid,
                         int group_id,
                         int target_property,
                         base::TimeTicks monotonic_time);

  AnimationPlaybackEvent(const AnimationPlaybackEvent& other);
  AnimationPlaybackEvent& operator=(const AnimationPlaybackEvent& other);

  ~AnimationPlaybackEvent();

  bool ShouldDispatchToKeyframeEffectAndModel() const;

  Type type;
  UniqueKeyframeModelId uid;
  int group_id;
  int target_property;
  base::TimeTicks monotonic_time;
  bool is_impl_only;

  // For continuing a scroll offset animation on the main thread.
  base::TimeTicks animation_start_time;
  std::unique_ptr<gfx::AnimationCurve> curve;
};

class CC_ANIMATION_EXPORT AnimationEvents : public MutatorEvents {
 public:
  AnimationEvents();

  // MutatorEvents implementation.
  ~AnimationEvents() override;
  bool IsEmpty() const override;

  const std::vector<AnimationPlaybackEvent>& events() const { return events_; }
  std::vector<AnimationPlaybackEvent>& events() { return events_; }

 private:
  std::vector<AnimationPlaybackEvent> events_;
};

}  // namespace cc

#endif  // CC_ANIMATION_ANIMATION_EVENTS_H_
