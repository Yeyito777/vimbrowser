// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/containers/circular_deque.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/numerics/checked_math.h"

namespace base::internal {

namespace {

void* AllocateBuffer(size_t buffer_capacity, size_t element_size) {
  void* buffer = malloc(CheckMul(element_size, buffer_capacity).ValueOrDie());
  CHECK(buffer);
  return buffer;
}

}  // namespace

CircularDequeBase::CircularDequeBase(size_t buffer_capacity,
                                     size_t element_size)
    : buffer_(AllocateBuffer(buffer_capacity, element_size)),
      buffer_capacity_(buffer_capacity) {}

CircularDequeBase::~CircularDequeBase() {
  free(buffer_);
}

void CircularDequeBase::TakeBuffer(CircularDequeBase& other) {
  free(buffer_);
  buffer_ = std::exchange(other.buffer_, nullptr);
  buffer_capacity_ = std::exchange(other.buffer_capacity_, 0u);
  begin_ = std::exchange(other.begin_, 0u);
  end_ = std::exchange(other.end_, 0u);
}

void CircularDequeBase::FreeBuffer() {
  CHECK_EQ(begin_, end_);
  free(buffer_);
  buffer_ = nullptr;
  buffer_capacity_ = 0;
  begin_ = 0;
  end_ = 0;
}

void CircularDequeBase::SetCapacity(size_t new_capacity,
                                    size_t element_size,
                                    RelocateFunction relocate) {
  // Use the capacity + 1 as the internal buffer size to differentiate empty and
  // full (see definition of buffer_capacity_).
  const size_t new_buffer_capacity = CheckAdd(new_capacity, 1u).ValueOrDie();
  char* const to =
      static_cast<char*>(AllocateBuffer(new_buffer_capacity, element_size));

  size_t size = 0;
  if (begin_ != end_) {
    CHECK_LE(begin_, buffer_capacity_);
    CHECK_LE(end_, buffer_capacity_);
    // The elements from begin_ on, up to the end of the buffer if they wrap
    // around there, followed by those at the start of the buffer if they do.
    const bool wraps = begin_ > end_;
    const size_t right_size = (wraps ? buffer_capacity_ : end_) - begin_;
    const size_t left_size = wraps ? end_ : 0u;
    size = right_size + left_size;
    CHECK_LE(size, new_buffer_capacity);

    char* const from = static_cast<char*>(buffer_);
    const auto move = [&](size_t from_index, size_t to_index, size_t count) {
      if (count == 0) {
        return;
      }
      // SAFETY: Both buffers hold their capacity times `element_size` bytes,
      // and the checks above keep these ranges inside of them.
      UNSAFE_BUFFERS({
        void* const source = from + from_index * element_size;
        void* const destination = to + to_index * element_size;
        if (relocate) {
          relocate(source, destination, count);
        } else {
          memcpy(destination, source, count * element_size);
        }
      });
    };
    move(begin_, 0u, right_size);
    move(0u, right_size, left_size);
  }

  free(buffer_);
  buffer_ = to;
  buffer_capacity_ = new_buffer_capacity;
  begin_ = 0;
  end_ = size;
}

void CircularDequeBase::ExpandCapacity(size_t additional_elements,
                                       size_t element_size,
                                       RelocateFunction relocate) {
  const size_t cur_size = Size();
  const size_t cur_capacity = Capacity();

  // Protect against overflow when adding `additional_elements`, and exceeding
  // the max allocation size.
  CHECK_LE(additional_elements, PTRDIFF_MAX - cur_size);

  size_t min_new_capacity = cur_size + additional_elements;
  if (cur_capacity >= min_new_capacity) {
    return;  // Already enough room.
  }

  min_new_capacity = std::max(min_new_capacity, kCircularBufferInitialCapacity);

  // std::vector always grows by at least 50%. blink::Deque grows by at least
  // 25%. We expect queue workloads to generally stay at a similar size and
  // grow less than a vector might, so use 25%.
  SetCapacity(std::max(min_new_capacity, cur_capacity + cur_capacity / 4u),
              element_size, relocate);
}

void CircularDequeBase::ShrinkCapacity(size_t element_size,
                                       RelocateFunction relocate) {
  const size_t cur_capacity = Capacity();
  // Don't auto-shrink below this size.
  if (cur_capacity <= kCircularBufferInitialCapacity) {
    return;
  }

  // Shrink when 100% of the size() is wasted.
  const size_t cur_size = Size();
  const size_t empty_spaces = cur_capacity - cur_size;
  if (empty_spaces < cur_size) {
    return;
  }

  // Leave 1/4 the size as free capacity, not going below the initial
  // capacity.
  const size_t new_capacity =
      std::max(kCircularBufferInitialCapacity, cur_size + cur_size / 4);
  if (new_capacity < cur_capacity) {
    SetCapacity(new_capacity, element_size, relocate);
  }
}

}  // namespace base::internal
