// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/annotation/annotation_agent_impl.h"

#include "base/trace_event/typed_macros.h"
#include "third_party/blink/public/mojom/input/focus_type.mojom-blink-forward.h"
#include "third_party/blink/public/mojom/scroll/scroll_into_view_params.mojom-blink.h"
#include "third_party/blink/renderer/core/annotation/annotation_agent_container_impl.h"
#include "third_party/blink/renderer/core/annotation/annotation_selector.h"
#include "third_party/blink/renderer/core/display_lock/display_lock_utilities.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/focus_params.h"
#include "third_party/blink/renderer/core/dom/node.h"
#include "third_party/blink/renderer/core/editing/ephemeral_range.h"
#include "third_party/blink/renderer/core/editing/markers/document_marker_controller.h"
#include "third_party/blink/renderer/core/editing/markers/text_fragment_marker.h"
#include "third_party/blink/renderer/core/editing/position_with_affinity.h"
#include "third_party/blink/renderer/core/editing/range_in_flat_tree.h"
#include "third_party/blink/renderer/core/editing/visible_units.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/settings.h"
#include "third_party/blink/renderer/core/frame/web_feature.h"
#include "third_party/blink/renderer/core/highlight/highlight_style_utils.h"
#include "third_party/blink/renderer/core/html/html_details_element.h"
#include "third_party/blink/renderer/core/layout/geometry/box_strut.h"
#include "third_party/blink/renderer/core/layout/geometry/physical_rect.h"
#include "third_party/blink/renderer/core/layout/hit_test_result.h"
#include "third_party/blink/renderer/core/layout/layout_object.h"
#include "third_party/blink/renderer/core/layout/layout_text.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/scroll/scroll_alignment.h"
#include "third_party/blink/renderer/core/scroll/scroll_into_view_util.h"
#include "third_party/blink/renderer/core/scroll/scrollable_area.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/heap/visitor.h"
#include "third_party/blink/renderer/platform/instrumentation/use_counter.h"
#include "third_party/blink/renderer/platform/wtf/casting.h"

namespace blink {

namespace {
bool IsValidRange(const RangeInFlatTree* range) {
  // An attached range may have !IsCollapsed but converting to EphemeralRange
  // results in IsCollapsed. For an example, see
  // AnnotationAgentImplTest.ScrollIntoViewCollapsedRange.
  bool is_valid = range && range->IsConnected() && !range->IsCollapsed() &&
                  !range->ToEphemeralRange().IsCollapsed();

  if (is_valid) {
    // TODO(crbug.com/410033683): Temporary to work around a crash.
    // DocumentMarkers work on EphemeralRange (i.e. not FlatTree) so when we try
    // to add a marker in ProcessAttachmentFinished, a well-ordered range in a
    // flat tree may become invalid due to slotted elements. DocumentMarkers
    // should maybe work on FlatTree types but for now just invalidate this
    // case.
    Position start = ToPositionInDOMTree(range->StartPosition());
    Position end = ToPositionInDOMTree(range->EndPosition());
    if (start > end) {
      return false;
    }
  }

  return is_valid;
}

bool HasMarkerAroundPosition(const HitTestResult& result,
                             DocumentMarker::MarkerType marker_type) {
  // Tree should be clean before accessing the position.
  // |HitTestResult::GetPosition| calls |PositionForPoint()| which requires
  // |kPrePaintClean|.
  DCHECK_GE(result.InnerNodeFrame()->GetDocument()->Lifecycle().GetState(),
            DocumentLifecycle::kPrePaintClean);

  auto* marker_controller =
      result.InnerNodeFrame()->GetDocument()->ExistingMarkers();
  if (!marker_controller) {
    return false;
  }
  PositionWithAffinity pos_with_affinity = result.GetPosition();
  const Position marker_position = pos_with_affinity.GetPosition();

  auto markers = marker_controller->MarkersAroundPosition(
      ToPositionInFlatTree(marker_position),
      DocumentMarker::MarkerTypes(marker_type));
  return !markers.empty();
}

}  // namespace

AnnotationAgentImpl::AnnotationAgentImpl(
    AnnotationAgentContainerImpl& owning_container,
    mojom::blink::AnnotationType annotation_type,
    AnnotationSelector& selector,
    AnnotationAgentContainerImpl::PassKey)
    : owning_container_(&owning_container),
      selector_(&selector),
      type_(annotation_type) {
  DCHECK(!IsAttached());
}

void AnnotationAgentImpl::Trace(Visitor* visitor) const {
  visitor->Trace(owning_container_);
  visitor->Trace(selector_);
  visitor->Trace(attached_range_);
  visitor->Trace(pending_range_);
}

void AnnotationAgentImpl::Attach(AnnotationAgentContainerImpl::PassKey) {
  TRACE_EVENT("blink", "AnnotationAgentImpl::Attach");
  CHECK(!IsAttached());
  CHECK(!pending_range_);
  CHECK(owning_container_->IsLifecycleCleanForAttachment());

  // We may still have an old range despite the CHECK above if the range become
  // collapsed due to DOM changes.
  attached_range_.Clear();

  // Create the search range within which the agent will attempt to match the
  // selector in.
  Document* document = owning_container_->GetSupplementable();
  Range* search_range = document->createRange();
  if (document->body()) {
    search_range->selectNode(document->body());
  }

  needs_attachment_ = false;
  selector_->FindRange(*search_range, AnnotationSelector::kSynchronous,
                       BindOnce(&AnnotationAgentImpl::DidFinishFindRange,
                                WrapWeakPersistent(this)));
}

bool AnnotationAgentImpl::IsAttached() const {
  return IsValidRange(attached_range_);
}

bool AnnotationAgentImpl::IsAttachmentPending() const {
  // This can be an invalid range but still returns true because the attachment
  // is still in progress until the DomMutation task runs in the next rAF.
  return pending_range_ != nullptr;
}

void AnnotationAgentImpl::ScrollIntoView(bool applies_focus) const {
  if (!IsAttached())
    return;

  EphemeralRangeInFlatTree range = attached_range_->ToEphemeralRange();
  CHECK(range.Nodes().begin() != range.Nodes().end());
  Node& first_node = *range.Nodes().begin();

  Document& document = *owning_container_->GetSupplementable();
  document.EnsurePaintLocationDataValidForNode(
      &first_node, DocumentUpdateReason::kFindInPage);

  Node* first_node_with_layout_object = nullptr;
  for (Node& node : range.Nodes()) {
    if (node.GetLayoutObject()) {
      first_node_with_layout_object = &node;
    }
  }

  // TODO(bokan): Text can be attached without having a LayoutObject since it
  // may be inside an unexpanded <details> element or inside a
  // `content-visibility: auto` subtree. In those cases we should make sure we
  // expand/make-visible the node. This is implemented in TextFragmentAnchor
  // but that doesn't cover all cases we can get here so we should migrate that
  // code here.
  if (!first_node_with_layout_object) {
    return;
  }

  // Set the bounding box height to zero because we want to center the top of
  // the text range.
  PhysicalRect bounding_box(ComputeTextRect(range));
  bounding_box.SetHeight(LayoutUnit());

  mojom::blink::ScrollIntoViewParamsPtr params =
      scroll_into_view_util::CreateScrollIntoViewParams(
          ScrollAlignment::CenterAlways(), ScrollAlignment::CenterAlways(),
          mojom::blink::ScrollType::kProgrammatic);
  params->cross_origin_boundaries = false;
  params->behavior = ComputeScrollIntoViewBehavior();

  if (applies_focus) {
    // If the first node accepts keyboard focus, move focus there to aid users
    // relying on keyboard navigation. If the node is not focusable, clear focus
    // so the next "Tab" press will start the search to find the next focusable
    // element from this element.
    auto* element = first_node_with_layout_object->parentElement();
    if (element && element->IsFocusable()) {
      document.SetFocusedElement(
          element, FocusParams(SelectionBehaviorOnFocus::kNone,
                               mojom::blink::FocusType::kNone, nullptr));
    } else {
      document.ClearFocusedElement();
    }
  }

  // Set the sequential focus navigation to the start of selection.
  // Even if this element isn't focusable, "Tab" press will
  // start the search to find the next focusable element from this element.
  document.SetSequentialFocusNavigationStartingPoint(
      first_node_with_layout_object);

  scroll_into_view_util::ScrollRectToVisible(
      *first_node_with_layout_object->GetLayoutObject(), bounding_box,
      std::move(params));
}

std::optional<mojom::blink::AnnotationType>
AnnotationAgentImpl::IsOverAnnotation(const HitTestResult& result) {
  if (!result.InnerNode() || !result.InnerNodeFrame()) {
    return std::nullopt;
  }

  if (HasMarkerAroundPosition(result,
                              DocumentMarker::MarkerType::kTextFragment)) {
    return mojom::blink::AnnotationType::kSharedHighlight;
  }

  return std::nullopt;
}

void AnnotationAgentImpl::DidFinishFindRange(const RangeInFlatTree* range) {
  TRACE_EVENT("blink", "AnnotationAgentImpl::DidFinishFindRange");

  pending_range_ = range;

  // In some cases, attaching to text can lead to DOM mutation. For example,
  // expanding <details> elements or unhiding an hidden=until-found element.
  // That needs to be done before processing the attachment (i.e. adding a
  // highlight). However, DOM/layout may not be safe to do here so we'll post a
  // task in that case.  However, if we don't need to perform those actions we
  // can avoid the extra post and just process the attachment now.
  if (!NeedsDOMMutationToAttach()) {
    ProcessAttachmentFinished();
  } else {
    // TODO(bokan): We may need to force an animation frame e.g. if we're in a
    // throttled iframe.
    Document& document = *owning_container_->GetSupplementable();
    document.EnqueueAnimationFrameTask(
        BindOnce(&AnnotationAgentImpl::PerformPreAttachDOMMutation,
                 WrapPersistent(this)));
  }
}

bool AnnotationAgentImpl::NeedsDOMMutationToAttach() const {
  if (!IsValidRange(pending_range_)) {
    return false;
  }

  EphemeralRangeInFlatTree range = pending_range_->ToEphemeralRange();

  // TODO(crbug.com/1252872): Only |first_node| is considered in the range, but
  // we should be considering the entire range of selected text for ancestor
  // unlocking as well.
  if (DisplayLockUtilities::NeedsActivationForFindInPage(range)) {
    return true;
  }

  return false;
}

void AnnotationAgentImpl::PerformPreAttachDOMMutation() {
  if (IsValidRange(pending_range_)) {
    // TODO(crbug.com/1252872): Only |first_node| is considered for the below
    // ancestor expanding code, but we should be considering the entire range
    // of selected text for ancestor unlocking as well.
    Node& first_node = *pending_range_->ToEphemeralRange().Nodes().begin();

    // Activate content-visibility:auto subtrees if needed.
    DisplayLockUtilities::ActivateFindInPageMatchRangeIfNeeded(
        pending_range_->ToEphemeralRange());

    // If the active match is hidden inside a <details> element or a
    // hidden=until-found element, then we should expand it so we can scroll to
    // it.
    if (DisplayLockUtilities::RevealAutoExpandableAncestors(first_node)
            .revealed_details) {
      UseCounter::Count(
          first_node.GetDocument(),
          WebFeature::kAutoExpandedDetailsForScrollToTextFragment);
    }

    // Ensure we leave clean layout since we'll be applying markers after this.
    first_node.GetDocument().UpdateStyleAndLayout(
        DocumentUpdateReason::kFindInPage);
  }

  ProcessAttachmentFinished();
}

void AnnotationAgentImpl::ProcessAttachmentFinished() {
  CHECK(!attached_range_);

  if (IsValidRange(pending_range_)) {
    attached_range_ = pending_range_;

    TRACE_EVENT_INSTANT("blink", "IsAttached");

    EphemeralRange dom_range =
        EphemeralRange(ToPositionInDOMTree(attached_range_->StartPosition()),
                       ToPositionInDOMTree(attached_range_->EndPosition()));
    Document* document = attached_range_->StartPosition().GetDocument();
    DCHECK(document);

    // Scroll-only annotations have no visible effect on the text.
    if (type_ == mojom::blink::AnnotationType::kSharedHighlight) {
      document->Markers().AddTextFragmentMarker(dom_range);
      document->Markers().MergeOverlappingMarkers(
          DocumentMarker::kTextFragment);
    }

    Node* anchor_node = attached_range_->StartPosition().AnchorNode();
    CHECK(anchor_node);
    if (anchor_node->IsInShadowTree()) {
      UseCounter::Count(document, WebFeature::kTextDirectiveInShadowDOM);
    }
  } else {
    TRACE_EVENT_INSTANT("blink", "NotAttached");
  }

  pending_range_.Clear();
}

mojom::blink::ScrollBehavior
AnnotationAgentImpl::ComputeScrollIntoViewBehavior() const {
  using mojom::blink::AnnotationType;
  using mojom::blink::ScrollBehavior;

  CHECK(owning_container_->GetSupplementable());
  Document* document = owning_container_->GetSupplementable();
  if (document->GetSettings() &&
      document->GetSettings()->GetPrefersReducedMotion()) {
    return ScrollBehavior::kInstant;
  }

  switch (type_) {
    case AnnotationType::kSharedHighlight:
      return ScrollBehavior::kAuto;
    case AnnotationType::kScrollOnly:
      // Use kInstant to match the behavior of browser-initiated scroll
      // restoration.
      return ScrollBehavior::kInstant;
  }
}

}  // namespace blink
