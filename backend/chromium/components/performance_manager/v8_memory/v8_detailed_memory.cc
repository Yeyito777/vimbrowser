// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/performance_manager/public/v8_memory/v8_detailed_memory.h"

#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/flat_map.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/sequence_checker.h"
#include "components/performance_manager/public/execution_context/execution_context.h"
#include "components/performance_manager/public/execution_context/execution_context_attached_data.h"
#include "components/performance_manager/public/graph/frame_node.h"
#include "components/performance_manager/public/graph/node_attached_data.h"
#include "components/performance_manager/public/graph/process_node.h"
#include "components/performance_manager/public/graph/worker_node.h"
#include "components/performance_manager/public/mojom/web_memory.mojom.h"
#include "components/performance_manager/public/render_process_host_proxy.h"
#include "content/public/browser/render_process_host.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/mojom/performance_manager/v8_detailed_memory_reporter.mojom.h"

using blink::ExecutionContextToken;
using blink::mojom::PerContextCanvasMemoryUsagePtr;
using blink::mojom::PerContextV8MemoryUsagePtr;

namespace performance_manager::v8_memory {

namespace {

// The last measurement of an execution context.
class ExecutionContextAttachedData
    : public execution_context::ExecutionContextAttachedData<
          ExecutionContextAttachedData> {
 public:
  explicit ExecutionContextAttachedData(
      const execution_context::ExecutionContext* ec) {}
  ~ExecutionContextAttachedData() override = default;

  ExecutionContextAttachedData(const ExecutionContextAttachedData&) = delete;
  ExecutionContextAttachedData& operator=(const ExecutionContextAttachedData&) =
      delete;

  static const V8DetailedMemoryExecutionContextData* GetData(
      const execution_context::ExecutionContext* ec) {
    const auto* ec_data = ExecutionContextAttachedData::Get(ec);
    return ec_data ? &ec_data->data_ : nullptr;
  }

 private:
  friend class NodeAttachedProcessData;

  V8DetailedMemoryExecutionContextData data_;
};

// Measures a renderer process and holds its last measurement.
class NodeAttachedProcessData
    : public NodeAttachedDataImpl<NodeAttachedProcessData> {
 public:
  explicit NodeAttachedProcessData(const ProcessNode* process_node)
      : process_node_(process_node) {}
  ~NodeAttachedProcessData() override = default;

  NodeAttachedProcessData(const NodeAttachedProcessData&) = delete;
  NodeAttachedProcessData& operator=(const NodeAttachedProcessData&) = delete;

  const V8DetailedMemoryProcessData* data() const {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    return data_available_ ? &data_ : nullptr;
  }

  void Measure(mojom::WebMemoryMeasurement::Mode mode,
               base::OnceClosure callback);

 private:
  void OnV8MemoryUsage(blink::mojom::PerProcessV8MemoryUsagePtr result);

  const raw_ptr<const ProcessNode> process_node_;

  // Waiting for the running measurement; none is running while this is empty.
  std::vector<base::OnceClosure> callbacks_
      GUARDED_BY_CONTEXT(sequence_checker_);

  mojo::Remote<blink::mojom::V8DetailedMemoryReporter> resource_usage_reporter_
      GUARDED_BY_CONTEXT(sequence_checker_);

  V8DetailedMemoryProcessData data_ GUARDED_BY_CONTEXT(sequence_checker_);
  bool data_available_ GUARDED_BY_CONTEXT(sequence_checker_) = false;

  SEQUENCE_CHECKER(sequence_checker_);

  base::WeakPtrFactory<NodeAttachedProcessData> weak_factory_
      GUARDED_BY_CONTEXT(sequence_checker_){this};
};

void NodeAttachedProcessData::Measure(mojom::WebMemoryMeasurement::Mode mode,
                                      base::OnceClosure callback) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  callbacks_.push_back(std::move(callback));
  if (callbacks_.size() > 1) {
    return;
  }

  if (!resource_usage_reporter_.is_bound()) {
    // This interface is implemented in //third_party/blink/renderer/controller.
    auto receiver = resource_usage_reporter_.BindNewPipeAndPassReceiver();
    if (auto* host = process_node_->GetRenderProcessHostProxy().Get()) {
      host->BindReceiver(std::move(receiver));
    }
  }

  using ReporterMode = blink::mojom::V8DetailedMemoryReporter::Mode;
  resource_usage_reporter_->GetV8MemoryUsage(
      mode == mojom::WebMemoryMeasurement::Mode::kEager ? ReporterMode::EAGER
                                                        : ReporterMode::DEFAULT,
      base::BindOnce(&NodeAttachedProcessData::OnV8MemoryUsage,
                     weak_factory_.GetWeakPtr()));
}

void NodeAttachedProcessData::OnV8MemoryUsage(
    blink::mojom::PerProcessV8MemoryUsagePtr result) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  // Distribute the data to the frames.
  // If a frame doesn't have corresponding data in the result, clear any data
  // it may have had. Any datum in the result that doesn't correspond to an
  // existing frame is likewise accrued to detached bytes.
  base::ByteSize detached_v8_memory_used;
  base::ByteSize shared_v8_memory_used;
  base::ByteSize blink_memory_used;

  // Create a mapping from token to execution context usage for the merge below.
  std::vector<std::pair<ExecutionContextToken, PerContextV8MemoryUsagePtr>>
      v8_memory;
  std::vector<std::pair<ExecutionContextToken, PerContextCanvasMemoryUsagePtr>>
      canvas_memory;
  for (auto& isolate : result->isolates) {
    for (auto& entry : isolate->contexts) {
      v8_memory.emplace_back(entry->token, std::move(entry));
    }
    for (auto& entry : isolate->canvas_contexts) {
      canvas_memory.emplace_back(entry->token, std::move(entry));
    }
    detached_v8_memory_used += isolate->detached_memory_used;
    shared_v8_memory_used += isolate->shared_memory_used;
    blink_memory_used += isolate->blink_memory_used;
  }

  size_t v8_frame_count = v8_memory.size();
  size_t canvas_frame_count = canvas_memory.size();

  base::flat_map<ExecutionContextToken, PerContextV8MemoryUsagePtr>
      associated_v8_memory(std::move(v8_memory));
  base::flat_map<ExecutionContextToken, PerContextCanvasMemoryUsagePtr>
      associated_canvas_memory(std::move(canvas_memory));
  // Validate that the frame tokens were all unique. If there are duplicates,
  // the map will arbitrarily drop all but one record per unique token.
  DCHECK_EQ(associated_v8_memory.size(), v8_frame_count);
  DCHECK_EQ(associated_canvas_memory.size(), canvas_frame_count);

  std::vector<const execution_context::ExecutionContext*> execution_contexts;
  for (auto* node : process_node_->GetFrameNodes()) {
    execution_contexts.push_back(
        execution_context::ExecutionContext::From(node));
  }
  for (auto* node : process_node_->GetWorkerNodes()) {
    execution_contexts.push_back(
        execution_context::ExecutionContext::From(node));
  }

  for (const execution_context::ExecutionContext* ec : execution_contexts) {
    auto it = associated_v8_memory.find(ec->GetToken());
    auto it_canvas = associated_canvas_memory.find(ec->GetToken());
    if (it == associated_v8_memory.end()) {
      // No data for this node, clear any data associated with it.
      // Note that we may have canvas memory for the context even if there
      // is no V8 memory (e.g. when the context was added after V8 memory
      // measurement but before canvas measurement). We drop such canvas
      // memory for simplicity because such case are rare and not important
      // for the users.
      ExecutionContextAttachedData::Destroy(ec);
    } else {
      ExecutionContextAttachedData* ec_data =
          ExecutionContextAttachedData::GetOrCreate(ec);
      ec_data->data_.set_v8_memory_used(it->second->memory_used);
      ec_data->data_.set_url(std::move(it->second->url));
      // Zero out this datum as its usage has been consumed.
      // We avoid erase() here because it may take O(n) time.
      it->second.reset();
      if (it_canvas != associated_canvas_memory.end()) {
        ec_data->data_.set_canvas_memory_used(it_canvas->second->memory_used);
      }
    }
  }

  for (const auto& it : associated_v8_memory) {
    if (it.second.is_null()) {
      // Execution context was already consumed.
      continue;
    }
    // Accrue the data for non-existent frames to detached bytes.
    detached_v8_memory_used += it.second->memory_used;
  }

  data_available_ = true;
  data_.set_detached_v8_memory_used(detached_v8_memory_used);
  data_.set_shared_v8_memory_used(shared_v8_memory_used);
  data_.set_blink_memory_used(blink_memory_used);

  for (auto& callback : std::exchange(callbacks_, {})) {
    std::move(callback).Run();
  }
}

}  // namespace

V8DetailedMemoryExecutionContextData::V8DetailedMemoryExecutionContextData() =
    default;
V8DetailedMemoryExecutionContextData::~V8DetailedMemoryExecutionContextData() =
    default;

// static
const V8DetailedMemoryExecutionContextData*
V8DetailedMemoryExecutionContextData::ForFrameNode(const FrameNode* node) {
  return ExecutionContextAttachedData::GetData(
      execution_context::ExecutionContext::From(node));
}

// static
const V8DetailedMemoryExecutionContextData*
V8DetailedMemoryExecutionContextData::ForWorkerNode(const WorkerNode* node) {
  return ExecutionContextAttachedData::GetData(
      execution_context::ExecutionContext::From(node));
}

// static
const V8DetailedMemoryProcessData* V8DetailedMemoryProcessData::ForProcessNode(
    const ProcessNode* node) {
  const auto* node_data = NodeAttachedProcessData::Get(node);
  return node_data ? node_data->data() : nullptr;
}

void MeasureV8Memory(const ProcessNode* process_node,
                     mojom::WebMemoryMeasurement::Mode mode,
                     base::OnceClosure callback) {
  NodeAttachedProcessData::GetOrCreate(process_node)
      ->Measure(mode, std::move(callback));
}

}  // namespace performance_manager::v8_memory
