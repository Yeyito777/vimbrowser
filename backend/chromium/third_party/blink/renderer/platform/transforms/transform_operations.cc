/*
 * Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
 * Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 *
 */

#include "third_party/blink/renderer/platform/transforms/transform_operations.h"

#include <algorithm>
#include <array>

#include "base/containers/span.h"
#include "third_party/blink/renderer/platform/geometry/blend.h"
#include "third_party/blink/renderer/platform/transforms/interpolated_transform_operation.h"
#include "third_party/blink/renderer/platform/transforms/matrix_3d_transform_operation.h"
#include "third_party/blink/renderer/platform/transforms/matrix_transform_operation.h"
#include "third_party/blink/renderer/platform/transforms/rotate_transform_operation.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"

namespace blink {

namespace {
using ApplyCallback =
    base::RepeatingCallback<TransformOperation*(TransformOperation* from,
                                                TransformOperation* to)>;

// Applies a given function (|ApplyCallback|) to matching pairs of operations.
TransformOperations ApplyFunctionToMatchingPrefix(
    ApplyCallback apply_cb,
    const TransformOperations& from,
    const TransformOperations& to,
    wtf_size_t matching_prefix_length,
    bool* success) {
  TransformOperations result;
  wtf_size_t from_size = from.Operations().size();
  wtf_size_t to_size = to.Operations().size();

  // If the lists matched entirely but one was shorter, |matching_prefix_length|
  // will be the length of the longer list and we implicitly consider the
  // missing functions to be matching identity operations.
  DCHECK(matching_prefix_length <= std::max(from_size, to_size));

  for (wtf_size_t i = 0; i < matching_prefix_length; i++) {
    TransformOperation* from_operation =
        (i < from_size) ? from.Operations()[i].Get() : nullptr;
    TransformOperation* to_operation =
        (i < to_size) ? to.Operations()[i].Get() : nullptr;

    TransformOperation* result_operation =
        apply_cb.Run(from_operation, to_operation);

    if (result_operation) {
      result.Operations().push_back(result_operation);
    } else {
      *success = false;
      return result;
    }
  }
  return result;
}

bool IsSingularMatrixOp(const TransformOperation& op) {
  if (op.GetType() == InterpolatedTransformOperation::OperationType::kMatrix) {
    return !To<MatrixTransformOperation>(op).Matrix().IsInvertible();
  }

  if (op.GetType() ==
      InterpolatedTransformOperation::OperationType::kMatrix3D) {
    return !To<Matrix3DTransformOperation>(op).Matrix().IsInvertible();
  }

  return false;
}

}  // namespace

bool TransformOperations::operator==(const TransformOperations& o) const {
  if (operations_.size() != o.operations_.size())
    return false;

  wtf_size_t s = operations_.size();
  for (wtf_size_t i = 0; i < s; i++) {
    if (*operations_[i] != *o.operations_[i])
      return false;
  }

  return true;
}

void TransformOperations::ApplyRemaining(const gfx::SizeF& border_box_size,
                                         wtf_size_t start,
                                         gfx::Transform& t) const {
  for (wtf_size_t i = start; i < operations_.size(); i++) {
    operations_[i]->Apply(t, border_box_size);
  }
}

TransformOperation::BoxSizeDependency TransformOperations::BoxSizeDependencies(
    wtf_size_t start) const {
  TransformOperation::BoxSizeDependency deps = TransformOperation::kDependsNone;
  for (wtf_size_t i = start; i < operations_.size(); i++) {
    deps = TransformOperation::CombineDependencies(
        deps, operations_[i]->BoxSizeDependencies());
  }
  return deps;
}

wtf_size_t TransformOperations::MatchingPrefixLength(
    const TransformOperations& other) const {
  wtf_size_t num_operations =
      std::min(Operations().size(), other.Operations().size());
  for (wtf_size_t i = 0; i < num_operations; ++i) {
    if (!Operations()[i]->CanBlendWith(*other.Operations()[i])) {
      // Remaining operations in each operations list require merging for
      // matrix/matrix3d interpolation.
      return i;
    }
  }
  // If the operations match to the length of the shorter list, then pad its
  // length with the matching identity operations.
  // https://drafts.csswg.org/css-transforms/#transform-function-lists
  return std::max(Operations().size(), other.Operations().size());
}

TransformOperation*
TransformOperations::BlendRemainingByUsingMatrixInterpolation(
    const TransformOperations& from,
    wtf_size_t matching_prefix_length,
    double progress,
    BoxSizeDependentMatrixBlending box_size_dependent) const {
  // Not safe to use a cached transform if any of the operations are size
  // dependent.
  if (BoxSizeDependencies(matching_prefix_length) ||
      from.BoxSizeDependencies(matching_prefix_length)) {
    if (box_size_dependent == BoxSizeDependentMatrixBlending::kDisallow) {
      return nullptr;
    }
    return MakeGarbageCollected<InterpolatedTransformOperation>(
        from, *this, matching_prefix_length, progress);
  }

  // Evaluate blended matrix here to avoid creating a nested data structure of
  // unbounded depth.
  gfx::Transform from_transform;
  gfx::Transform to_transform;
  from.ApplyRemaining(gfx::SizeF(), matching_prefix_length, from_transform);
  ApplyRemaining(gfx::SizeF(), matching_prefix_length, to_transform);

  // Fallback to discrete interpolation if either transform matrix is singular.
  if (!(from_transform.IsInvertible() && to_transform.IsInvertible())) {
    return nullptr;
  }

  if (!to_transform.Blend(from_transform, progress) && progress < 0.5)
    to_transform = from_transform;

  return MakeGarbageCollected<Matrix3DTransformOperation>(to_transform);
}

// https://drafts.csswg.org/css-transforms-1/#interpolation-of-transforms
// TODO(crbug.com/914397): Consolidate blink and cc implementations of transform
// interpolation.
TransformOperations TransformOperations::Blend(
    const TransformOperations& from,
    double progress,
    BoxSizeDependentMatrixBlending box_size_dependent) const {
  if (from == *this || (!from.size() && !size()))
    return *this;

  wtf_size_t matching_prefix_length = MatchingPrefixLength(from);
  wtf_size_t max_path_length =
      std::max(Operations().size(), from.Operations().size());

  bool success = true;
  TransformOperations result = ApplyFunctionToMatchingPrefix(
      BindRepeating(
          [](double progress, TransformOperation* from,
             TransformOperation* to) {
            // Where the lists matched but one was longer, the shorter list is
            // padded with nullptr that represent matching identity operations.
            return to ? to->Blend(from, progress)
                      : (from ? from->Blend(nullptr, progress, true) : nullptr);
          },
          progress),
      from, *this, matching_prefix_length, &success);
  if (success && matching_prefix_length < max_path_length) {
    TransformOperation* matrix_op = BlendRemainingByUsingMatrixInterpolation(
        from, matching_prefix_length, progress, box_size_dependent);
    if (matrix_op)
      result.Operations().push_back(matrix_op);
    else
      success = false;
  }
  if (!success) {
    return progress < 0.5 ? from : *this;
  }
  return result;
}

TransformOperations TransformOperations::Accumulate(
    const TransformOperations& to) const {
  if (!to.size() && !size())
    return *this;

  bool success = true;
  wtf_size_t matching_prefix_length = MatchingPrefixLength(to);
  wtf_size_t max_path_length =
      std::max(Operations().size(), to.Operations().size());

  // Accumulate matching pairs of transform functions.
  TransformOperations result = ApplyFunctionToMatchingPrefix(
      BindRepeating([](TransformOperation* from, TransformOperation* to) {
        if (to && from)
          return from->Accumulate(*to);
        // Where the lists matched but one was longer, the shorter list is
        // padded with nullptr that represent matching identity operations. For
        // any function, accumulate(f, identity) == f, so just return f.
        return to ? to : from;
      }),
      *this, to, matching_prefix_length, &success);

  // Then, if there are leftover non-matching functions, accumulate the
  // remaining matrices.
  if (success && matching_prefix_length < max_path_length) {
    gfx::Transform from_transform;
    gfx::Transform to_transform;
    ApplyRemaining(gfx::SizeF(), matching_prefix_length, from_transform);
    to.ApplyRemaining(gfx::SizeF(), matching_prefix_length, to_transform);

    TransformOperation* from_matrix =
        MakeGarbageCollected<Matrix3DTransformOperation>(from_transform);
    TransformOperation* to_matrix =
        MakeGarbageCollected<Matrix3DTransformOperation>(to_transform);
    TransformOperation* matrix_op = from_matrix->Accumulate(*to_matrix);

    if (matrix_op)
      result.Operations().push_back(matrix_op);
    else
      success = false;
  }

  // On failure, behavior is to replace.
  return success ? result : to;
}

bool TransformOperations::CanSmoothlyBlendWith(
    const TransformOperations& other) const {
  // When blending transform lists, we start with pairwise blending while the
  // type of operation matches between the two lists. Matrices need to be
  // checked if singular single matrix decomposition is not possible when the
  // matrix is singular.
  if (ContainsSingularMatrixTransform() ||
      other.ContainsSingularMatrixTransform()) {
    return false;
  }

  // Remaining transforms in list after the matching prefix are combined into
  // a matrix transform. The trailing matrix transforms cannot be smoothly
  // blended if singular since matrix decomposition is not possible.
  wtf_size_t matching_prefix_length = MatchingPrefixLength(other);
  if (IsMergedTransformSingular(matching_prefix_length) ||
      other.IsMergedTransformSingular(matching_prefix_length)) {
    return false;
  }
  return true;
}

bool TransformOperations::ContainsSingularMatrixTransform() const {
  for (const auto& operation : operations_) {
    if (IsSingularMatrixOp(*operation)) {
      return true;
    }
  }
  return false;
}

bool TransformOperations::IsMergedTransformSingular(
    wtf_size_t starting_offset) const {
  gfx::Transform transform;
  ApplyRemaining(gfx::SizeF(), starting_offset, transform);
  return !transform.IsInvertible();
}

TransformOperations TransformOperations::Add(
    const TransformOperations& addend) const {
  TransformOperations result;
  result.operations_ = Operations();
  result.operations_.append_range(addend.Operations());
  return result;
}

TransformOperations TransformOperations::Zoom(double factor) const {
  TransformOperations result;
  for (auto& transform_operation : operations_)
    result.operations_.push_back(transform_operation->Zoom(factor));
  return result;
}

}  // namespace blink
