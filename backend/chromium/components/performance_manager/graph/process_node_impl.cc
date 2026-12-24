// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/performance_manager/graph/process_node_impl.h"

#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/memory/raw_ptr.h"
#include "components/performance_manager/graph/frame_node_impl.h"
#include "components/performance_manager/graph/graph_impl.h"
#include "components/performance_manager/graph/page_node_impl.h"
#include "components/performance_manager/graph/worker_node_impl.h"
#include "components/performance_manager/public/performance_manager.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/tracing_support.h"
#include "mojo/public/cpp/bindings/message.h"
#include "third_party/perfetto/include/perfetto/tracing/track.h"

namespace performance_manager {

namespace {

perfetto::StaticString PriorityToString(
    const base::Process::Priority& priority) {
  return perfetto::StaticString(base::ProcessPriorityToString(priority));
}

FrameNodeImpl* GetFrameNode(content::RenderFrameHost* render_frame_host) {
  if (!render_frame_host) {
    return nullptr;
  }
  base::WeakPtr<FrameNode> frame_node =
      PerformanceManager::GetFrameNodeForRenderFrameHost(render_frame_host);
  return frame_node ? FrameNodeImpl::FromNode(frame_node.get()) : nullptr;
}

}  // namespace

ProcessNodeImpl::ProcessNodeImpl(RenderProcessHostProxy proxy,
                                 base::Process::Priority priority)
    : render_process_host_proxy_(std::move(proxy)),
      tracing_track_(content::GetChildProcessTracingTrack(
          render_process_host_proxy_.child_process_id())),
      priority_(priority,
                perfetto::NamedTrack("Priority", 0, tracing_track_),
                PriorityToString) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  CHECK(render_process_host_proxy_.is_valid());
}

ProcessNodeImpl::~ProcessNodeImpl() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  CHECK(frame_nodes_.empty());
  // Crash if this process node is destroyed while still hosting a worker node.
  // TODO(crbug.com/40051698): Turn this into a DCHECK once the issue is
  //                                  resolved.
  CHECK(worker_nodes_.empty());
}

void ProcessNodeImpl::BindRenderProcessCoordinationUnit(
    mojo::PendingReceiver<mojom::ProcessCoordinationUnit> receiver) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // A RenderProcessHost can be reused if the backing process suddenly dies, in
  // which case we will receive a new receiver from the newly spawned process.
  render_process_receiver_.reset();
  render_process_receiver_.Bind(std::move(receiver));
}

void ProcessNodeImpl::SetMainThreadTaskLoadIsLow(
    bool main_thread_task_load_is_low) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  main_thread_task_load_is_low_.SetAndMaybeNotify(this,
                                                  main_thread_task_load_is_low);
}

void ProcessNodeImpl::SetIframeAttributionData(
    const blink::LocalFrameToken& frame_token,
    mojom::IframeAttributionDataPtr iframe_attribution_data) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  FrameNodeImpl* frame_node =
      GetFrameNode(content::RenderFrameHost::FromFrameToken(
          content::GlobalRenderFrameHostToken(GetRenderProcessHostId().value(),
                                              frame_token)));
  if (!frame_node) {
    pending_iframe_attribution_data_.insert_or_assign(
        frame_token, std::move(iframe_attribution_data));
    return;
  }
  if (!frame_node->SetLocalIframeAttributionData(
          std::move(iframe_attribution_data))) {
    mojo::ReportBadMessage("invalid IframeAttributionData");
  }
}

void ProcessNodeImpl::OnRemoteIframeAttached(
    const blink::LocalFrameToken& parent_frame_token,
    const blink::RemoteFrameToken& remote_frame_token,
    mojom::IframeAttributionDataPtr iframe_attribution_data) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // RemoteFrameTokens are issued by the browser to a renderer, so if we receive
  // an IPC from a renderer using that token, then the corresponding
  // RenderFrameProxyHost and FrameNode should exist. If not, either a renderer
  // is sending bad data, or the frame has subsequently been torn down (the IPC
  // races with frame death). Since the two cases can't be distinguished, DON'T
  // report a bad message if the token can't be resolved.
  FrameNodeImpl* frame_node =
      GetFrameNode(content::RenderFrameHost::FromPlaceholderToken(
          GetRenderProcessHostId().value(), remote_frame_token));
  if (!frame_node) {
    return;
  }
  FrameNodeImpl* parent_frame_node = frame_node->parent_frame_node();
  if (!parent_frame_node) {
    // This may happen for custom HTML elements. Ignore such calls.
    return;
  }
  if (parent_frame_node->process_node() != this ||
      parent_frame_node->GetFrameToken() != parent_frame_token) {
    mojo::ReportBadMessage("OnRemoteIframeAttached has wrong parent frame");
    return;
  }
  frame_node->SetIframeAttributionData(std::move(iframe_attribution_data));
}

std::optional<int32_t> ProcessNodeImpl::GetExitStatus() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return exit_status_;
}

bool ProcessNodeImpl::GetMainThreadTaskLoadIsLow() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return main_thread_task_load_is_low_.value();
}

RenderProcessHostId ProcessNodeImpl::GetRenderProcessHostId() const {
  return GetRenderProcessHostProxy().render_process_host_id();
}

const RenderProcessHostProxy& ProcessNodeImpl::GetRenderProcessHostProxy()
    const {
  return render_process_host_proxy_;
}

base::Process::Priority ProcessNodeImpl::GetPriority() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return priority_.value();
}

ProcessNode::NodeSetView<FrameNodeImpl*> ProcessNodeImpl::frame_nodes() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return NodeSetView<FrameNodeImpl*>(frame_nodes_);
}

perfetto::Track ProcessNodeImpl::tracing_track() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return tracing_track_;
}

mojom::IframeAttributionDataPtr
ProcessNodeImpl::TakePendingIframeAttributionData(
    const blink::LocalFrameToken& frame_token) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  auto entry = pending_iframe_attribution_data_.extract(frame_token);
  return entry ? std::move(entry.mapped()) : nullptr;
}

void ProcessNodeImpl::SetProcessExitStatus(int32_t exit_status) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // This may occur as the first event seen in the case where the process
  // fails to start or suffers a startup crash.
  exit_status_ = exit_status;

  // No more message should be received from this process.
  render_process_receiver_.reset();
  pending_iframe_attribution_data_.clear();
}

void ProcessNodeImpl::OnProcessLaunched() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // Clear the exit status for the previous process (if any).
  exit_status_.reset();
}

void ProcessNodeImpl::AddFrame(FrameNodeImpl* frame_node) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  const bool inserted = frame_nodes_.insert(frame_node).second;
  DCHECK(inserted);
}

void ProcessNodeImpl::RemoveFrame(FrameNodeImpl* frame_node) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(frame_nodes_.contains(frame_node));
  frame_nodes_.erase(frame_node);
}

void ProcessNodeImpl::AddWorker(WorkerNodeImpl* worker_node) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  const bool inserted = worker_nodes_.insert(worker_node).second;
  DCHECK(inserted);
}

void ProcessNodeImpl::RemoveWorker(WorkerNodeImpl* worker_node) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(worker_nodes_.contains(worker_node));
  worker_nodes_.erase(worker_node);
}

void ProcessNodeImpl::set_priority(base::Process::Priority priority) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  priority_.SetAndMaybeNotify(this, priority);
}

base::WeakPtr<ProcessNodeImpl> ProcessNodeImpl::GetWeakPtr() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return weak_factory_.GetWeakPtr();
}

ProcessNode::NodeSetView<const FrameNode*> ProcessNodeImpl::GetFrameNodes()
    const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  CHECK(graph()->NodeEdgesArePublic(this) || frame_nodes_.empty());
  return NodeSetView<const FrameNode*>(frame_nodes_);
}

ProcessNode::NodeSetView<const WorkerNode*> ProcessNodeImpl::GetWorkerNodes()
    const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  CHECK(graph()->NodeEdgesArePublic(this) || worker_nodes_.empty());
  return NodeSetView<const WorkerNode*>(worker_nodes_);
}

void ProcessNodeImpl::OnInitializingProperties() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  NodeAttachedDataStorage::Create(this);
}

void ProcessNodeImpl::OnUninitializingEdges() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // All child frames should have been removed before the process is removed.
  DCHECK(frame_nodes_.empty());
}

void ProcessNodeImpl::CleanUpNodeState() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DestroyNodeInlineDataStorage();
}

}  // namespace performance_manager
