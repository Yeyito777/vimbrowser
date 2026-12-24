// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/page/focusgroup_controller.h"

#include "third_party/blink/public/mojom/input/focus_type.mojom-blink.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/flat_tree_traversal.h"
#include "third_party/blink/renderer/core/dom/focus_params.h"
#include "third_party/blink/renderer/core/dom/focusgroup_flags.h"
#include "third_party/blink/renderer/core/events/keyboard_event.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/input/event_handler.h"
#include "third_party/blink/renderer/core/page/focus_controller.h"
#include "third_party/blink/renderer/core/page/focusgroup_controller_utils.h"

namespace blink {

using utils = FocusgroupControllerUtils;

// static
bool FocusgroupController::HandleArrowKeyboardEvent(KeyboardEvent* event,
                                                    const LocalFrame* frame) {
  DCHECK(frame);
  DCHECK(frame->DomWindow());
  ExecutionContext* context = frame->DomWindow()->GetExecutionContext();
  DCHECK(RuntimeEnabledFeatures::FocusgroupEnabled(context));

  if (!frame->GetDocument())
    return false;

  Element* focused = frame->GetDocument()->FocusedElement();
  if (!focused || focused != event->RawTarget()) {
    // The FocusgroupController shouldn't handle this arrow key event when the
    // focus already moved to a different element than where it came from. The
    // webpage likely had a key-handler that moved the focus.
    return false;
  }

  // Resolve the logical direction from the focused element's writing mode.
  // This means arrow keys follow the element's local writing direction: in an
  // RTL context ArrowLeft is forward-inline, in vertical-rl ArrowDown is
  // forward-inline, etc.
  FocusgroupDirection direction =
      utils::FocusgroupDirectionForEvent(event, *focused);
  if (direction == FocusgroupDirection::kNone) {
    return false;
  }

  // If the currently focused element is (or is within) an arrow key handler
  // for its focusgroup owner on the navigation axis, do not run focusgroup
  // arrow navigation. The interactive control's native arrow-key behavior
  // should take precedence. Note: Unlike some controls (e.g., text inputs),
  // scroll containers don't consume arrow key events; they scroll but allow
  // the event to propagate. This check is necessary to prevent focusgroup
  // navigation from interfering with native scrolling.
  if (utils::IsInArrowKeyHandler(*focused, direction)) {
    return false;
  }

  return Advance(focused, direction);
}

// static
bool FocusgroupController::Advance(Element* initial_element,
                                   FocusgroupDirection direction) {
  // Only allow linear focusgroup navigation when the focus is on a focusgroup
  // item.
  Element* owner = utils::FindNearestFocusgroupAncestor(initial_element);
  if (!owner) {
    return false;
  }
  if (!utils::IsFocusgroupItemWithOwner(initial_element, owner)) {
    return false;
  }

  FocusgroupData owner_data = owner->GetFocusgroupData();
  if (!utils::IsAxisSupported(owner_data.flags, direction)) {
    // Axis not supported; no navigation allowed.
    return false;
  }

  // Attempt to find next candidate in chosen direction.
  Element* candidate =
      utils::NextFocusgroupItemInDirection(owner, initial_element, direction);
  if (candidate) {
    Focus(candidate, direction);
    return true;
  }

  // No candidate found – wrap if allowed for the given direction.
  if (!utils::WrapsInDirection(owner_data.flags, direction)) {
    return false;
  }
  Element* wrap_item =
      utils::WrappedFocusgroupCandidate(owner, initial_element, direction);
  if (!wrap_item) {
    return false;
  }
  Focus(wrap_item, direction);
  return true;
}

// static
void FocusgroupController::Focus(Element* element,
                                 FocusgroupDirection direction) {
  DCHECK(element);
  element->Focus(FocusParams(SelectionBehaviorOnFocus::kReset,
                             utils::IsDirectionForward(direction)
                                 ? mojom::blink::FocusType::kForward
                                 : mojom::blink::FocusType::kBackward,
                             nullptr));
}

}  // namespace blink
