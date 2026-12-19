// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/loader/anchor_element_interaction_tracker.h"

#include <algorithm>

#include "third_party/blink/public/common/features.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/event_type_names.h"
#include "third_party/blink/renderer/core/events/pointer_event.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/html/html_anchor_element.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"

namespace blink {

BASE_FEATURE(kPreloadingNoSamePageFragmentAnchorTracking,
             base::FEATURE_ENABLED_BY_DEFAULT);

const char AnchorElementInteractionTracker::kSupplementName[] =
    "AnchorElementInteractionTracker";

AnchorElementInteractionTracker::AnchorElementInteractionTracker(
    Document& document)
    : Supplement<Document>(document),
      interaction_host_(document.GetExecutionContext()),
      hover_timer_(document.GetTaskRunner(TaskType::kUserInteraction),
                   this,
                   &AnchorElementInteractionTracker::HoverTimerFired) {
  document.GetFrame()->GetBrowserInterfaceBroker().GetInterface(
      interaction_host_.BindNewPipeAndPassReceiver(
          document.GetTaskRunner(TaskType::kInternalDefault)));
}

void AnchorElementInteractionTracker::Trace(Visitor* visitor) const {
  visitor->Trace(interaction_host_);
  visitor->Trace(hover_timer_);
  Supplement<Document>::Trace(visitor);
}

// static
void AnchorElementInteractionTracker::OnPointerEvent(Document& document,
                                                     EventTarget& target,
                                                     const PointerEvent& event) {
  if (!event.isPrimary() || !document.GetFrame() ||
      document.GetFrame()->IsProvisional() || !document.GetExecutionContext()) {
    return;
  }
  const auto& type = event.type();
  if (type == event_type_names::kPointerdown && !event.IsLinkClickButton()) {
    return;
  }
  Node* node = target.ToNode();
  while (node && !IsA<HTMLAnchorElementBase>(node)) {
    node = node->parentNode();
  }
  if (!node) {
    return;
  }

  const KURL url = To<HTMLAnchorElementBase>(node)->Href();
  if (!url.ProtocolIsInHttpFamily() ||
      (url.HasFragmentIdentifier() &&
       base::FeatureList::IsEnabled(
           kPreloadingNoSamePageFragmentAnchorTracking) &&
       EqualIgnoringFragmentIdentifier(url, node->GetDocument().Url()))) {
    return;
  }

  auto* tracker = Supplement<Document>::From<AnchorElementInteractionTracker>(
      document);
  if (type == event_type_names::kPointerout) {
    if (tracker) {
      tracker->pending_.erase(url);
      if (tracker->pending_.empty()) {
        tracker->hover_timer_.Stop();
      }
    }
    return;
  }
  if (!tracker) {
    tracker = MakeGarbageCollected<AnchorElementInteractionTracker>(document);
    ProvideTo(document, tracker);
  }
  if (!tracker->interaction_host_.is_bound()) {
    return;
  }
  if (type == event_type_names::kPointerdown) {
    tracker->interaction_host_->OnPointerDown(url);
  } else if (type == event_type_names::kPointerover) {
    tracker->StartHover(url);
  }
}

void AnchorElementInteractionTracker::StartHover(const KURL& url) {
  constexpr auto kModerateDelay = base::Milliseconds(200);
  const auto now = base::TimeTicks::Now();
  Hover deadlines{base::TimeTicks::Max(), now + kModerateDelay};
  if (base::FeatureList::IsEnabled(features::kPreloadingEagerHoverHeuristics)) {
    deadlines.eager =
        now + features::kPreloadingEagerHoverHeuristicsDwellTime.Get();
  }
  if (!pending_.insert(url, deadlines).is_new_entry) {
    return;
  }
  const auto delay = std::min(deadlines.eager, deadlines.moderate) - now;
  if (!hover_timer_.IsActive() || delay < hover_timer_.NextFireInterval()) {
    hover_timer_.StartOneShot(delay, FROM_HERE);
  }
}

void AnchorElementInteractionTracker::HoverTimerFired(TimerBase*) {
  if (!interaction_host_.is_bound()) {
    pending_.clear();
    return;
  }

  const auto now = base::TimeTicks::Now();
  auto next = base::TimeTicks::Max();
  Vector<KURL> finished;
  for (auto& entry : pending_) {
    auto& deadlines = entry.value;
    if (deadlines.eager <= now) {
      interaction_host_->OnPointerHoverEager(entry.key);
      deadlines.eager = base::TimeTicks::Max();
    }
    if (deadlines.moderate <= now) {
      interaction_host_->OnPointerHoverModerate(entry.key);
      deadlines.moderate = base::TimeTicks::Max();
    }
    const auto remaining = std::min(deadlines.eager, deadlines.moderate);
    if (remaining.is_max()) {
      finished.push_back(entry.key);
    } else {
      next = std::min(next, remaining);
    }
  }
  for (const auto& url : finished) {
    pending_.erase(url);
  }
  if (!next.is_max()) {
    hover_timer_.StartOneShot(next - now, FROM_HERE);
  }
}

}  // namespace blink
