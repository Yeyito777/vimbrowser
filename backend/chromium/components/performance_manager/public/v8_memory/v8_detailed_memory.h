// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PERFORMANCE_MANAGER_PUBLIC_V8_MEMORY_V8_DETAILED_MEMORY_H_
#define COMPONENTS_PERFORMANCE_MANAGER_PUBLIC_V8_MEMORY_V8_DETAILED_MEMORY_H_

#include <optional>
#include <string>

#include "base/byte_size.h"
#include "base/functional/callback_forward.h"
#include "components/performance_manager/public/mojom/web_memory.mojom.h"

namespace performance_manager {

class FrameNode;
class ProcessNode;
class WorkerNode;

namespace v8_memory {

// The memory V8 uses in each frame, as last measured by MeasureV8Memory().
// Everything here must be used on the graph sequence.

class V8DetailedMemoryExecutionContextData {
 public:
  V8DetailedMemoryExecutionContextData();
  ~V8DetailedMemoryExecutionContextData();

  // Returns memory used by V8 for this frame at the last
  // measurement.
  base::ByteSize v8_memory_used() const { return v8_memory_used_; }

  void set_v8_memory_used(base::ByteSize v8_memory_used) {
    v8_memory_used_ = v8_memory_used;
  }

  // Returns the memory used by canvas elements for this frame at the
  // last measurement. It is empty if the frame has no canvas elements.
  std::optional<base::ByteSize> canvas_memory_used() const {
    return canvas_memory_used_;
  }

  void set_canvas_memory_used(base::ByteSize canvas_memory_used) {
    canvas_memory_used_ = canvas_memory_used;
  }

  // TODO(crbug.com/40093136): Remove this once PlzDedicatedWorker ships. Until
  // then the browser does not know URLs of dedicated workers, so we pass them
  // together with the measurement result and store in ExecutionContext data.
  std::optional<std::string> url() const { return url_; }

  void set_url(std::optional<std::string> url) { url_ = std::move(url); }

  // Returns frame data for the given node, or nullptr if no measurement has
  // been taken. The returned pointer must only be accessed on the graph
  // sequence and may go invalid at any time after leaving the calling scope.
  static const V8DetailedMemoryExecutionContextData* ForFrameNode(
      const FrameNode* node);
  static const V8DetailedMemoryExecutionContextData* ForWorkerNode(
      const WorkerNode* node);

 private:
  base::ByteSize v8_memory_used_;
  std::optional<base::ByteSize> canvas_memory_used_;
  std::optional<std::string> url_;
};

class V8DetailedMemoryProcessData {
 public:
  V8DetailedMemoryProcessData() = default;

  // Returns the memory used by V8 at the last measurement in this process that
  // could not be attributed to a frame.
  base::ByteSize detached_v8_memory_used() const {
    return detached_v8_memory_used_;
  }

  void set_detached_v8_memory_used(base::ByteSize detached_v8_memory_used) {
    detached_v8_memory_used_ = detached_v8_memory_used;
  }

  // Returns the memory used by V8 at the last measurement in this process that
  // are shared between all frames.
  base::ByteSize shared_v8_memory_used() const {
    return shared_v8_memory_used_;
  }

  void set_shared_v8_memory_used(base::ByteSize shared_v8_memory_used) {
    shared_v8_memory_used_ = shared_v8_memory_used;
  }

  // Returns the memory used by Blink heaps corresponding to V8
  // isolates at the last measurement in this process that are shared between
  // all frames.
  base::ByteSize blink_memory_used() const { return blink_memory_used_; }

  void set_blink_memory_used(base::ByteSize blink_memory_used) {
    blink_memory_used_ = blink_memory_used;
  }

  // Returns process data for the given node, or nullptr if no measurement has
  // been taken. The returned pointer must only be accessed on the graph
  // sequence and may go invalid at any time after leaving the calling scope.
  static const V8DetailedMemoryProcessData* ForProcessNode(
      const ProcessNode* node);

 private:
  base::ByteSize detached_v8_memory_used_;
  base::ByteSize shared_v8_memory_used_;
  base::ByteSize blink_memory_used_;
};

// Asks the renderer behind `process_node` to measure the memory V8 uses in each
// of its frames and workers during a garbage collection: soon, or at once if
// `mode` is kEager. A process already being measured is not asked again;
// `callback` then runs with the result on its way. `callback` is dropped if the
// process node goes away first.
void MeasureV8Memory(const ProcessNode* process_node,
                     mojom::WebMemoryMeasurement::Mode mode,
                     base::OnceClosure callback);

}  // namespace v8_memory

}  // namespace performance_manager

#endif  // COMPONENTS_PERFORMANCE_MANAGER_PUBLIC_V8_MEMORY_V8_DETAILED_MEMORY_H_
