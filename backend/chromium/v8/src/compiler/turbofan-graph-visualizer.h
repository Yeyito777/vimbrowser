// Copyright 2013 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef V8_COMPILER_TURBOFAN_GRAPH_VISUALIZER_H_
#define V8_COMPILER_TURBOFAN_GRAPH_VISUALIZER_H_

#include <iosfwd>

#include "src/common/globals.h"

namespace v8 {
namespace internal {
namespace compiler {

class TFGraph;
class Schedule;

struct AsRPO {
  explicit AsRPO(const TFGraph& g) : graph(g) {}
  const TFGraph& graph;
};

V8_EXPORT_PRIVATE std::ostream& operator<<(std::ostream& os, const AsRPO& ad);

struct AsScheduledGraph {
  explicit AsScheduledGraph(const Schedule* schedule) : schedule(schedule) {}
  const Schedule* schedule;
};

std::ostream& operator<<(std::ostream& os, const AsScheduledGraph& scheduled);

}  // namespace compiler
}  // namespace internal
}  // namespace v8

#endif  // V8_COMPILER_TURBOFAN_GRAPH_VISUALIZER_H_
