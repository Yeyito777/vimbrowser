// Copyright 2024 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef V8_MAGLEV_MAGLEV_POST_HOC_OPTIMIZATIONS_PROCESSORS_H_
#define V8_MAGLEV_MAGLEV_POST_HOC_OPTIMIZATIONS_PROCESSORS_H_

#include <type_traits>

#include "src/compiler/heap-refs.h"
#include "src/maglev/maglev-compilation-info.h"
#include "src/maglev/maglev-graph-printer.h"
#include "src/maglev/maglev-graph-processor.h"
#include "src/maglev/maglev-graph.h"
#include "src/maglev/maglev-interpreter-frame-state.h"
#include "src/maglev/maglev-ir.h"
#include "src/zone/zone-containers.h"

namespace v8::internal::maglev {

// Recomputes the use hints for all Phi nodes in the graph. This is
// necessary after inlining, as the original use hints may be out of date.
// For example, a Phi node in the caller's graph might now be used by a node
// from the inlined function, and this new use needs to be recorded.
//
// This processor first clears all existing use hints on all Phi nodes. Then,
// it iterates through all nodes in the graph and re-calculates the use hints
// for any Phi nodes that are used as inputs.
class RecomputePhiUseHintsProcessor {
 public:
#define TRACE_PHI_USE_HINTS(x)                                \
  do {                                                        \
    if (V8_UNLIKELY(v8_flags.trace_maglev_phi_untagging)) {   \
      StdoutStream() << "[phi use hints] " << x << std::endl; \
    }                                                         \
  } while (false)

  explicit RecomputePhiUseHintsProcessor(Zone* zone) : live_loop_phis_(zone) {}

  void PreProcessGraph(Graph* graph) {}
  void PostProcessGraph(Graph* graph) {}
  void PostProcessBasicBlock(BasicBlock* block) {}
  BlockProcessResult PreProcessBasicBlock(BasicBlock* block) {
    if (!block->has_phi()) return BlockProcessResult::kContinue;
    Phi::List& phis = *block->phis();
    bool is_loop_header = block->is_loop();
    for (auto it = phis.begin(); it != phis.end(); ++it) {
      TRACE_PHI_USE_HINTS(
          "cleaning use hints for "
          << PrintNodeLabel(*it)
          << " previous values:  use_reprs=" << (*it)->use_repr_hints()
          << " and same_loop_use_reprs=" << (*it)->same_loop_use_repr_hints());
      it->ClearUseHints();
      if (is_loop_header) {
        live_loop_phis_.insert(*it);
      }
    }
    return BlockProcessResult::kContinue;
  }
  void PostPhiProcessing() {}

  ProcessResult Process(JumpLoop* node, const ProcessingState& state) {
    BasicBlock* loop_header = node->target();
    DCHECK(loop_header->is_loop());
    if (!loop_header->has_phi()) return ProcessResult::kContinue;
    Phi::List& phis = *loop_header->phis();
    for (auto it = phis.begin(); it != phis.end(); ++it) {
      for (Input input : it->inputs()) {
        if (!input.node()) continue;
        if (Phi* input_phi = input.node()->TryCast<Phi>()) {
          input_phi->RecordUseReprHint((*it)->use_repr_hints());
          TRACE_PHI_USE_HINTS("updating use hints for "
                              << PrintNodeLabel(input_phi)
                              << ": use_reprs=" << input_phi->use_repr_hints()
                              << " and same_loop_use_reprs="
                              << input_phi->same_loop_use_repr_hints());
        }
      }
      DCHECK(live_loop_phis_.contains(*it));
      live_loop_phis_.erase(*it);
    }
    return ProcessResult::kContinue;
  }

  ProcessResult Process(Phi* node, const ProcessingState& state) {
    return ProcessResult::kContinue;
  }

  ProcessResult Process(CheckSmi* node, const ProcessingState& state) {
    return ProcessResult::kContinue;
  }

  ProcessResult Process(NodeBase* node, const ProcessingState& state) {
    DCHECK(!node->Is<Phi>());
    if (ValueNode* value_node = node->TryCast<ValueNode>()) {
      if (value_node->use_count() == 0 &&
          !value_node->properties().is_required_when_unused()) {
        return ProcessResult::kContinue;
      }
    }
    for (Input input : node->inputs()) {
      if (!input.node()) continue;
      if (Phi* phi = input.node()->TryCast<Phi>()) {
        UseRepresentation use_repr = UseRepresentation::kTagged;
        if (node->is_conversion()) {
          use_repr = UseRepresentationFromValue(
              node->Cast<ValueNode>()->value_representation());
        } else if (IsTruncatingToInt32(node->opcode())) {
          use_repr = UseRepresentation::kTruncatedInt32;
        } else if (node->Is<NumberToString>()) {
          use_repr = UseRepresentation::kTaggedForNumberToString;
        }
        phi->RecordUseReprHint(UseRepresentationSet{use_repr},
                               live_loop_phis_.contains(phi));
        TRACE_PHI_USE_HINTS(
            "updating use hints for "
            << PrintNodeLabel(phi) << ": use_reprs=" << phi->use_repr_hints()
            << " and same_loop_use_reprs=" << phi->same_loop_use_repr_hints()
            << " after visiting input " << PrintNode(node));
      }
    }
    return ProcessResult::kContinue;
  }

 private:
  ZoneAbslFlatHashSet<Phi*> live_loop_phis_;

  constexpr UseRepresentation UseRepresentationFromValue(
      ValueRepresentation repr) {
    switch (repr) {
      case ValueRepresentation::kInt32:
        return UseRepresentation::kInt32;
      case ValueRepresentation::kUint32:
        return UseRepresentation::kUint32;
      case ValueRepresentation::kFloat64:
        return UseRepresentation::kFloat64;
      case ValueRepresentation::kHoleyFloat64:
        return UseRepresentation::kHoleyFloat64;
      default:
        return UseRepresentation::kTagged;
    }
    UNREACHABLE();
  }
#undef TRACE_PHI_USE_HINTS
};

template <typename NodeT>
constexpr bool CanBeStoreToNonEscapedObject() {
  return CanBeStoreToNonEscapedObject(NodeBase::opcode_of<NodeT>);
}

class AnyUseMarkingProcessor {
 public:
  void PreProcessGraph(Graph* graph) {}
  void PostProcessBasicBlock(BasicBlock* block) {}
  BlockProcessResult PreProcessBasicBlock(BasicBlock* block) {
    return BlockProcessResult::kContinue;
  }
  void PostPhiProcessing() {}

  template <typename NodeT>
  ProcessResult Process(NodeT* node, const ProcessingState& state) {
    if constexpr (IsValueNode(Node::opcode_of<NodeT>) &&
                  (!NodeT::kProperties.is_required_when_unused() ||
                   std::is_same_v<ArgumentsElements, NodeT>)) {
      if (!node->is_used()) {
        if (!node->unused_inputs_were_visited()) {
          DropInputUses(node);
        }
        if constexpr (std::is_same_v<NodeT, InitialValue>) {
          node->mark_unused();
        }
        return ProcessResult::kRemove;
      }
    }

    if constexpr (CanBeStoreToNonEscapedObject<NodeT>()) {
      if (node->input(0).node()->template Is<InlinedAllocation>()) {
        stores_to_allocations_.push_back(node);
      }
    }

    return ProcessResult::kContinue;
  }

  ProcessResult Process(Dead* node, const ProcessingState& state) {
    return ProcessResult::kRemove;
  }

  void PostProcessGraph(Graph* graph) {
    RunEscapeAnalysis(graph);
    DropUseOfValueInStoresToCapturedAllocations();
  }

 private:
  std::vector<Node*> stores_to_allocations_;

  void EscapeAllocation(Graph* graph, InlinedAllocation* alloc,
                        Graph::SmallAllocationVector& deps) {
    if (alloc->HasBeenAnalysed() && alloc->HasEscaped()) return;
    alloc->SetEscaped();
    for (auto dep : deps) {
      EscapeAllocation(graph, dep,
                       graph->allocations_escape_map().find(dep)->second);
    }
  }

  void VerifyEscapeAnalysis(Graph* graph) {
#ifdef DEBUG
    for (const auto& it : graph->allocations_escape_map()) {
      auto* alloc = it.first;
      DCHECK(alloc->HasBeenAnalysed());
      if (alloc->HasEscaped()) {
        for (auto* dep : it.second) {
          DCHECK(dep->HasEscaped());
        }
      }
    }
#endif  // DEBUG
  }

  void RunEscapeAnalysis(Graph* graph) {
    for (auto& it : graph->allocations_escape_map()) {
      auto* alloc = it.first;
      if (alloc->HasBeenAnalysed()) continue;
      // Check if all its uses are non escaping.
      if (alloc->HasEscapingUses()) {
        // Escape this allocation and all its dependencies.
        EscapeAllocation(graph, alloc, it.second);
      } else {
        // Try to capture the allocation. This can still change if a escaped
        // allocation has this value as one of its dependencies.
        alloc->SetElided();
      }
    }
    // Check that we've reached a fixpoint.
    VerifyEscapeAnalysis(graph);
  }

  void DropUseOfValueInStoresToCapturedAllocations() {
    for (Node* node : stores_to_allocations_) {
      InlinedAllocation* alloc =
          node->input(0).node()->Cast<InlinedAllocation>();
      // Since we don't analyze if allocations will escape until a fixpoint,
      // this could drop an use of an allocation and turn it non-escaping.
      if (alloc->HasBeenElided()) {
        // Skip first input.
        for (int i = 1; i < node->input_count(); i++) {
          DropInputUses(node->input(i));
        }
      }
    }
  }

  void DropInputUses(Input input) {
    ValueNode* input_node = input.node();
    if (input_node->properties().is_required_when_unused() &&
        !input_node->Is<ArgumentsElements>())
      return;
    input_node->remove_use();
    if (!input_node->is_used() && !input_node->unused_inputs_were_visited()) {
      DropInputUses(input_node);
    }
  }

  void DropInputUses(ValueNode* node) {
    for (Input input : node->inputs()) {
      DropInputUses(input);
    }
    DCHECK(!node->properties().can_eager_deopt());
    DCHECK(!node->properties().can_lazy_deopt());
    node->mark_unused_inputs_visited();
  }
};

class DeadNodeSweepingProcessor {
 public:
  void PreProcessGraph(Graph* graph) {
    if (graph->has_graph_labeller()) {
      labeller_ = graph->graph_labeller();
    }
  }
  void PostProcessGraph(Graph* graph) {}
  void PostProcessBasicBlock(BasicBlock* block) {}
  BlockProcessResult PreProcessBasicBlock(BasicBlock* block) {
    return BlockProcessResult::kContinue;
  }
  void PostPhiProcessing() {}

  ProcessResult Process(AllocationBlock* node, const ProcessingState& state) {
    // Note: this need to be done before ValueLocationConstraintProcessor, since
    // it access the allocation offsets.
    int size = 0;
    for (auto alloc : node->allocation_list()) {
      if (alloc->HasEscaped()) {
        alloc->set_offset(size);
        size += alloc->size();
      }
    }
    // ... and update its size.
    node->set_size(size);
    // If size is zero, then none of the inlined allocations have escaped, we
    // can remove the allocation block.
    if (size == 0) return ProcessResult::kRemove;
    return ProcessResult::kContinue;
  }

  ProcessResult Process(InlinedAllocation* node, const ProcessingState& state) {
    // Remove inlined allocation that became non-escaping.
    if (!node->HasEscaped()) {
      if (v8_flags.trace_maglev_escape_analysis) {
        std::cout << "* Removing allocation node " << PrintNodeLabel(node)
                  << std::endl;
      }
      return ProcessResult::kRemove;
    }
    return ProcessResult::kContinue;
  }

  template <typename NodeT>
  ProcessResult Process(NodeT* node, const ProcessingState& state) {
    if constexpr (IsValueNode(Node::opcode_of<NodeT>) &&
                  (!NodeT::kProperties.is_required_when_unused() ||
                   std::is_same_v<ArgumentsElements, NodeT>)) {
      if (!node->is_used()) {
        return ProcessResult::kRemove;
      }
      return ProcessResult::kContinue;
    }

    if constexpr (CanBeStoreToNonEscapedObject<NodeT>()) {
      if (InlinedAllocation* object =
              node->input(0).node()->template TryCast<InlinedAllocation>()) {
        if (!object->HasEscaped()) {
          if (v8_flags.trace_maglev_escape_analysis) {
            std::cout << "* Removing store node " << PrintNodeLabel(node)
                      << " to allocation " << PrintNodeLabel(object)
                      << std::endl;
          }
          return ProcessResult::kRemove;
        }
      }
    }
    return ProcessResult::kContinue;
  }

 private:
  MaglevGraphLabeller* labeller_ = nullptr;
};

}  // namespace v8::internal::maglev

#endif  // V8_MAGLEV_MAGLEV_POST_HOC_OPTIMIZATIONS_PROCESSORS_H_
