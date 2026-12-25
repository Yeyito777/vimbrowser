// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/input/touch_action_util.h"

#include "third_party/blink/renderer/core/dom/node.h"
#include "third_party/blink/renderer/core/layout/layout_box.h"

namespace blink {
namespace touch_action_util {

TouchAction ComputeEffectiveTouchAction(const Node& node) {
  if (LayoutObject* layout_object = node.GetLayoutObject()) {
    return layout_object->StyleRef().EffectiveTouchAction();
  }
  return TouchAction::kAuto;
}

TouchAction EffectiveTouchActionAtPointerDown(const WebPointerEvent& event,
                                              const Node* pointerdown_node) {
  DCHECK(event.GetType() == WebInputEvent::Type::kPointerDown);
  DCHECK(pointerdown_node);

  TouchAction effective_touch_action =
      ComputeEffectiveTouchAction(*pointerdown_node);

  if ((effective_touch_action & TouchAction::kPanX) != TouchAction::kNone) {
    // Effective touch action is computed during style before we know whether
    // any ancestor supports horizontal scrolling, so we need to check it here.
    if (LayoutBox::HasHorizontallyScrollableAncestor(
            pointerdown_node->GetLayoutObject())) {
      // If the node or its parent is horizontal scrollable, we need to disable
      // swipe to move cursor.
      effective_touch_action |= TouchAction::kInternalPanXScrolls;
    }
  }

  return effective_touch_action;
}

}  // namespace touch_action_util
}  // namespace blink
