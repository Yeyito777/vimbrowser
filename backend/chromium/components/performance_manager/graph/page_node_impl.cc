// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/performance_manager/graph/page_node_impl.h"

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/trace_event/typed_macros.h"
#include "base/unguessable_token.h"
#include "components/performance_manager/graph/frame_node_impl.h"
#include "components/performance_manager/graph/graph_impl.h"
#include "components/performance_manager/graph/process_node_impl.h"
#include "components/performance_manager/public/render_frame_host_proxy.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/perfetto/include/perfetto/tracing/tracing.h"
#include "third_party/perfetto/include/perfetto/tracing/track.h"
#include "third_party/perfetto/include/perfetto/tracing/track_event_args.h"

namespace performance_manager {

namespace {

// Creates a collapsible global track to hold all PageNode tracing tracks.
perfetto::NamedTrack CreatePageGroupTrack() {
  return perfetto::NamedTrack("PageNodes", 0, perfetto::Track::Global(0));
}

// Creates a tracing track for the PageNode identified by `token`.
perfetto::NamedTrack CreatePageNodeTrack(const base::UnguessableToken& token) {
  static const base::NoDestructor<
      base::trace_event::TrackRegistration<perfetto::NamedTrack>>
      page_group_track(CreatePageGroupTrack());
  auto track =
      perfetto::NamedTrack("PageNode", base::UnguessableTokenHash()(token),
                           page_group_track->track())
          .disable_sibling_merge();
  return track;
}

perfetto::StaticString PageNodeLoadingStateToString(
    const PageNode::LoadingState& loading_state) {
  switch (loading_state) {
    case PageNode::LoadingState::kLoadingNotStarted:
      return nullptr;
    case PageNode::LoadingState::kLoading:
      return "Loading";
    case PageNode::LoadingState::kLoadingTimedOut:
      return "LoadingTimedOut";
    case PageNode::LoadingState::kLoadedBusy:
      return "LoadedBusy";
    case PageNode::LoadingState::kLoadedIdle:
      return nullptr;
  }
  NOTREACHED();
}

perfetto::StaticString PageNodeVisibilityToString(const bool& is_visible) {
  if (is_visible) {
    return "Visible";
  } else {
    return "Not Visible";
  }
}

}  // namespace

PageNodeImpl::PageNodeImpl(bool is_visible)
    : tracing_track_(CreatePageNodeTrack(page_token_.value())),
      loading_track_("Loading", 0, *tracing_track_),
      is_visible_(is_visible, *tracing_track_, PageNodeVisibilityToString),
      loading_state_(LoadingState::kLoadingNotStarted,
                     loading_track_,
                     PageNodeLoadingStateToString) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
}

PageNodeImpl::~PageNodeImpl() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
}

bool PageNodeImpl::IsVisible() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return is_visible_.value();
}

bool PageNodeImpl::IsBeingMirrored() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return is_being_mirrored_.value();
}

PageNode::LoadingState PageNodeImpl::GetLoadingState() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return loading_state_.value();
}

base::WeakPtr<PageNode> PageNodeImpl::GetWeakPtr() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return weak_factory_.GetWeakPtr();
}

void PageNodeImpl::AddFrame(base::PassKey<FrameNodeImpl>,
                            FrameNodeImpl* frame_node) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(frame_node);
  DCHECK_EQ(this, frame_node->page_node());
  DCHECK(graph()->NodeInGraph(frame_node));

  ++frame_node_count_;

  if (frame_node->parent_frame_node() == nullptr) {
    main_frame_nodes_.insert(frame_node);
  }
}

void PageNodeImpl::TraceFrame(base::PassKey<FrameNodeImpl>,
                              FrameNodeImpl* frame_node) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(frame_node);
  DCHECK(graph()->NodeInGraph(frame_node));
  auto frame_track = perfetto::NamedTrack::FromPointer("FrameNodes", frame_node,
                                                       tracing_track());
  // Unmatched end event is a no-op.
  TRACE_EVENT_END("performance_manager.graph", frame_track);
  TRACE_EVENT_BEGIN(
      "performance_manager.graph",
      perfetto::StaticString(frame_node->IsMainFrame() ? "MainFrame" : "Frame"),
      frame_track, perfetto::TerminatingFlow::FromPointer(frame_node));
}

void PageNodeImpl::RemoveFrame(base::PassKey<FrameNodeImpl>,
                               FrameNodeImpl* frame_node) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(frame_node);
  DCHECK_EQ(this, frame_node->page_node());
  DCHECK(graph()->NodeInGraph(frame_node));

  --frame_node_count_;
  if (frame_node->parent_frame_node() == nullptr) {
    size_t removed = main_frame_nodes_.erase(frame_node);
    DCHECK_EQ(1u, removed);
  }
  auto frame_track = perfetto::NamedTrack::FromPointer("FrameNodes", frame_node,
                                                       tracing_track());
  TRACE_EVENT_END("performance_manager.graph", frame_track);
}

void PageNodeImpl::SetLoadingState(LoadingState loading_state) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  loading_state_.SetAndMaybeNotify(this, loading_state);
}

void PageNodeImpl::SetIsVisible(bool is_visible) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  is_visible_.SetAndMaybeNotify(this, is_visible);
}

void PageNodeImpl::SetIsBeingMirrored(bool is_being_mirrored) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  is_being_mirrored_.SetAndMaybeNotify(this, is_being_mirrored);
}

FrameNodeImpl* PageNodeImpl::main_frame_node() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (main_frame_nodes_.empty()) {
    return nullptr;
  }

  // Return the current frame node if there is one. Iterating over this set is
  // fine because it is almost always of length 1 or 2.
  for (FrameNodeImpl* frame : main_frame_nodes()) {
    if (frame->IsCurrent()) {
      return frame;
    }
  }

  // Otherwise, return any old main frame node.
  return *main_frame_nodes().begin();
}

PageNode::NodeSetView<FrameNodeImpl*> PageNodeImpl::main_frame_nodes() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return NodeSetView<FrameNodeImpl*>(main_frame_nodes_);
}

void PageNodeImpl::OnInitializingProperties() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  NodeAttachedDataStorage::Create(this);
}

void PageNodeImpl::OnBeforeLeavingGraph() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  DCHECK_EQ(0u, frame_node_count_);
}

void PageNodeImpl::CleanUpNodeState() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DestroyNodeInlineDataStorage();
}

}  // namespace performance_manager
