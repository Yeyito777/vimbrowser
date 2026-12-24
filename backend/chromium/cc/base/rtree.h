// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_BASE_RTREE_H_
#define CC_BASE_RTREE_H_

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "ui/gfx/geometry/rect.h"

namespace cc {

// The following description and most of the implementation is borrowed from
// Skia's SkRTree implementation.
//
// An R-Tree implementation. In short, it is a balanced n-ary tree containing a
// hierarchy of bounding rectangles.
//
// It only supports bulk-loading, i.e. creation from a batch of bounding
// rectangles. This performs a bottom-up bulk load using the STR
// (sort-tile-recursive) algorithm.
//
// Things to do: Experiment with other bulk-load algorithms (in particular the
// Hilbert pack variant, which groups rects by position on the Hilbert curve, is
// probably worth a look). There also exist top-down bulk load variants
// (VAMSplit, TopDownGreedy, etc).
//
// For more details see:
//
//  Beckmann, N.; Kriegel, H. P.; Schneider, R.; Seeger, B. (1990).
//  "The R*-tree: an efficient and robust access method for points and
//  rectangles"
template <typename T>
class RTree {
 public:
  RTree();
  RTree(const RTree&) = delete;
  ~RTree();

  RTree& operator=(const RTree&) = delete;

  // Constructs the rtree from a given container of gfx::Rects. Queries using
  // Search will then return indices into this container.
  template <typename Container>
  void Build(const Container& items);

  // Build helper that takes a functions to provide rects and payloads.
  // `bounds_getter(i)` should return the gfx::Rect representing the bounds of
  // the ith item, and `payload_getter(i)` should return the payload (aka T) of
  // the ith item.
  template <typename BoundsFunctor, typename PayloadFunctor>
  void Build(size_t item_count,
             const BoundsFunctor& bounds_getter,
             const PayloadFunctor& payload_getter);

  // If false, this rtree does not have valid bounds and:
  //  - Search* will have degraded performance.
  bool has_valid_bounds() const { return has_valid_bounds_; }

  // Given a query rect, for each element that intersects the rect,
  // result_handler is called with the payload and the rect of the element,
  // in the order they appeared in the initial container.
  template <typename ResultFunctor>
  void Search(const gfx::Rect& query,
              const ResultFunctor& result_handler) const;

  // Given a query rect, returns elements that intersect the rect. Elements are
  // returned in the order they appeared in the initial container.
  void Search(const gfx::Rect& query,
              std::vector<T>* results,
              std::vector<gfx::Rect>* rects = nullptr) const;

  // Returns the total bounds of all items in this rtree.
  std::optional<gfx::Rect> bounds() const;

  // Returns respective bounds of all items in this rtree in the order of items.
  // Production code except tracing should not use this method.
  std::map<T, gfx::Rect> GetAllBoundsForTracing() const;

 private:
  // These values were empirically determined to produce reasonable performance
  // in most cases.
  static constexpr uint32_t kMinChildren = 6;
  static constexpr uint32_t kMaxChildren = 11;

  // An element of the tree.
  struct Leaf {
    Leaf(T payload, const gfx::Rect& bounds)
        : payload(std::move(payload)), bounds(bounds) {}

    T payload;
    gfx::Rect bounds;
  };

  // Bulk-loading puts the children of a node next to each other, so a node only
  // needs the range of its children. They are in `leaves_` for the root of a
  // tree without other nodes and for the first `num_leaf_parents_` of `nodes_`,
  // and in `nodes_` otherwise.
  struct Node {
    gfx::Rect bounds;
    uint32_t first_child = 0;
    uint32_t num_children = 0;
  };

  // `child_bounds(i)` returns the bounds of the ith leaf or node.
  template <typename BoundsFunctor>
  Node MakeNode(uint32_t first_child,
                uint32_t num_children,
                const BoundsFunctor& child_bounds);

  // Appends the parents of the given range of leaves or nodes to `nodes_`.
  template <typename BoundsFunctor>
  void AppendParents(uint32_t first_child,
                     uint32_t num_children,
                     const BoundsFunctor& child_bounds);

  template <typename ResultFunctor>
  void SearchChildren(const Node& node,
                      bool children_are_leaves,
                      const gfx::Rect& query,
                      const ResultFunctor& result_handler) const;

  // The elements in the order they appeared in the initial container.
  std::vector<Leaf> leaves_;
  // All nodes except the root, from the parents of the leaves upwards.
  std::vector<Node> nodes_;
  Node root_;
  uint32_t num_leaf_parents_ = 0;

  // If false, the rtree encountered overflow does not have reliable bounds.
  bool has_valid_bounds_ = true;
};

template <typename T>
RTree<T>::RTree() = default;

template <typename T>
RTree<T>::~RTree() = default;

template <typename T>
template <typename Container>
void RTree<T>::Build(const Container& items) {
  Build(
      items.size(), [&items](size_t index) { return items[index]; },
      [](size_t index) { return index; });
}

template <typename T>
template <typename BoundsFunctor, typename PayloadFunctor>
void RTree<T>::Build(size_t item_count,
                     const BoundsFunctor& bounds_getter,
                     const PayloadFunctor& payload_getter) {
  DCHECK(leaves_.empty());

  leaves_.reserve(item_count);
  for (size_t i = 0; i < item_count; i++) {
    const gfx::Rect& bounds = bounds_getter(i);
    if (bounds.IsEmpty()) {
      continue;
    }
    leaves_.emplace_back(payload_getter(i), bounds);
  }
  leaves_.shrink_to_fit();
  if (leaves_.empty()) {
    return;
  }

  uint32_t first_child = 0;
  uint32_t num_children = base::checked_cast<uint32_t>(leaves_.size());

  // Every level has as few nodes as possible. The total is less than
  // num_children / (kMaxChildren - 1) plus one per level.
  size_t node_count = 0;
  for (size_t n = num_children; n > kMaxChildren;) {
    n = (n + kMaxChildren - 1) / kMaxChildren;
    node_count += n;
  }
  nodes_.reserve(node_count);

  const auto leaf_bounds = [this](uint32_t index) {
    return leaves_[index].bounds;
  };
  const auto node_bounds = [this](uint32_t index) {
    return nodes_[index].bounds;
  };

  if (num_children <= kMaxChildren) {
    root_ = MakeNode(first_child, num_children, leaf_bounds);
    return;
  }
  AppendParents(first_child, num_children, leaf_bounds);
  num_children = num_leaf_parents_ = static_cast<uint32_t>(nodes_.size());
  while (num_children > kMaxChildren) {
    AppendParents(first_child, num_children, node_bounds);
    first_child += num_children;
    num_children = static_cast<uint32_t>(nodes_.size()) - first_child;
  }
  root_ = MakeNode(first_child, num_children, node_bounds);
  DCHECK_EQ(nodes_.size(), node_count);
}

template <typename T>
template <typename BoundsFunctor>
void RTree<T>::AppendParents(uint32_t first_child,
                             uint32_t num_children,
                             const BoundsFunctor& child_bounds) {
  DCHECK_GT(num_children, kMaxChildren);

  // TODO(vmpstr): Investigate if branches should be sorted in y.
  // The comment from Skia reads:
  // We might sort our branches here, but we expect Blink gives us a reasonable
  // x,y order. Skipping a call to sort (in Y) here resulted in a 17% win for
  // recording with negligible difference in playback speed.

  // If the remainder isn't enough to fill a node, the first node gets fewer
  // children to make up for it.
  uint32_t children_in_node = kMaxChildren;
  const uint32_t remainder = num_children % kMaxChildren;
  if (remainder > 0 && remainder < kMinChildren) {
    children_in_node -= kMinChildren - remainder;
  }

  const uint32_t end = first_child + num_children;
  while (first_child < end) {
    children_in_node = std::min(children_in_node, end - first_child);
    nodes_.push_back(MakeNode(first_child, children_in_node, child_bounds));
    first_child += children_in_node;
    children_in_node = kMaxChildren;
  }
}

template <typename T>
template <typename BoundsFunctor>
auto RTree<T>::MakeNode(uint32_t first_child,
                        uint32_t num_children,
                        const BoundsFunctor& child_bounds) -> Node {
  // We use a custom union instead of gfx::Rect::Union here, since this
  // bypasses some empty checks and extra setters, which improves
  // performance.
  const gfx::Rect first_bounds = child_bounds(first_child);
  int x = first_bounds.x();
  int y = first_bounds.y();
  int right = first_bounds.right();
  int bottom = first_bounds.bottom();
  for (uint32_t i = 1; i < num_children; ++i) {
    const gfx::Rect bounds = child_bounds(first_child + i);
    x = std::min(x, bounds.x());
    y = std::min(y, bounds.y());
    right = std::max(right, bounds.right());
    bottom = std::max(bottom, bounds.bottom());
  }

  Node node;
  node.first_child = first_child;
  node.num_children = num_children;
  node.bounds.SetRect(x, y, base::ClampSub(right, x),
                      base::ClampSub(bottom, y));

  // If we had to clamp right/bottom values, we've overflowed.
  if (node.bounds.right() != right || node.bounds.bottom() != bottom) {
    has_valid_bounds_ = false;
  }
  return node;
}

template <typename T>
template <typename ResultFunctor>
void RTree<T>::Search(const gfx::Rect& query,
                      const ResultFunctor& result_handler) const {
  if (!has_valid_bounds_) {
    // The bounds of any node may have overflowed. Check every element.
    for (const Leaf& leaf : leaves_) {
      if (query.Intersects(leaf.bounds)) {
        result_handler(leaf.payload, leaf.bounds);
      }
    }
  } else if (query.Intersects(root_.bounds)) {
    SearchChildren(root_, nodes_.empty(), query, result_handler);
  }
}

template <typename T>
void RTree<T>::Search(const gfx::Rect& query,
                      std::vector<T>* results,
                      std::vector<gfx::Rect>* rects) const {
  results->clear();
  if (rects) {
    rects->clear();
  }
  Search(query, [results, rects](const T& payload, const gfx::Rect& rect) {
    results->push_back(payload);
    if (rects) {
      rects->push_back(rect);
    }
  });
}

template <typename T>
template <typename ResultFunctor>
void RTree<T>::SearchChildren(const Node& node,
                              bool children_are_leaves,
                              const gfx::Rect& query,
                              const ResultFunctor& result_handler) const {
  if (children_are_leaves) {
    for (const Leaf& leaf :
         base::span(leaves_).subspan(node.first_child, node.num_children)) {
      if (query.Intersects(leaf.bounds)) {
        result_handler(leaf.payload, leaf.bounds);
      }
    }
    return;
  }
  // The children of a node are on the same level.
  children_are_leaves = node.first_child < num_leaf_parents_;
  for (const Node& child :
       base::span(nodes_).subspan(node.first_child, node.num_children)) {
    if (query.Intersects(child.bounds)) {
      SearchChildren(child, children_are_leaves, query, result_handler);
    }
  }
}

template <typename T>
std::optional<gfx::Rect> RTree<T>::bounds() const {
  if (has_valid_bounds_) {
    return root_.bounds;
  }
  return std::nullopt;
}

template <typename T>
std::map<T, gfx::Rect> RTree<T>::GetAllBoundsForTracing() const {
  std::map<T, gfx::Rect> results;
  for (const Leaf& leaf : leaves_) {
    results[leaf.payload] = leaf.bounds;
  }
  return results;
}

}  // namespace cc

#endif  // CC_BASE_RTREE_H_
