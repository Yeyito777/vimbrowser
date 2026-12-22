// Copyright 2016 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef V8_COMPILER_BYTECODE_LIVENESS_MAP_H_
#define V8_COMPILER_BYTECODE_LIVENESS_MAP_H_

#include <algorithm>
#include <memory>
#include <string>

#include "src/base/vector.h"
#include "src/utils/bit-vector.h"
#include "src/zone/zone.h"

namespace v8 {
namespace internal {

class Zone;

namespace compiler {

class BytecodeLivenessState : public ZoneObject {
 public:
  class Iterator {
   public:
    int operator*() const {
      // Subtract one to compensate for the accumulator at the start of the
      // bit vector.
      return *it_ - 1;
    }

    void operator++() { return ++it_; }

    bool operator!=(const Iterator& other) const { return it_ != other.it_; }

   private:
    static constexpr struct StartTag {
    } kStartTag = {};
    static constexpr struct EndTag {
    } kEndTag = {};
    explicit Iterator(const BytecodeLivenessState& liveness, StartTag)
        : it_(liveness.bit_vector_.begin()) {
      // If we're not at the end, and the current value is the accumulator, skip
      // over it.
      if (it_ != liveness.bit_vector_.end() && *it_ == 0) {
        ++it_;
      }
    }
    explicit Iterator(const BytecodeLivenessState& liveness, EndTag)
        : it_(liveness.bit_vector_.end()) {}

    BitVector::Iterator it_;
    friend class BytecodeLivenessState;
  };

  BytecodeLivenessState(int register_count, Zone* zone)
      : bit_vector_(register_count + 1, zone) {}
  BytecodeLivenessState(const BytecodeLivenessState&) = delete;
  BytecodeLivenessState& operator=(const BytecodeLivenessState&) = delete;

  BytecodeLivenessState(const BytecodeLivenessState& other, Zone* zone)
      : bit_vector_(other.bit_vector_, zone) {}

  bool RegisterIsLive(int index) const {
    DCHECK_GE(index, 0);
    DCHECK_LT(index, bit_vector_.length() - 1);
    return bit_vector_.Contains(index + 1);
  }

  bool AccumulatorIsLive() const { return bit_vector_.Contains(0); }

  bool Equals(const BytecodeLivenessState& other) const {
    return bit_vector_.Equals(other.bit_vector_);
  }

  void MarkRegisterLive(int index) {
    DCHECK_GE(index, 0);
    DCHECK_LT(index, bit_vector_.length() - 1);
    bit_vector_.Add(index + 1);
  }

  void MarkRegisterDead(int index) {
    DCHECK_GE(index, 0);
    DCHECK_LT(index, bit_vector_.length() - 1);
    bit_vector_.Remove(index + 1);
  }

  void MarkAccumulatorLive() { bit_vector_.Add(0); }

  void MarkAccumulatorDead() { bit_vector_.Remove(0); }

  void MarkAllLive() { bit_vector_.AddAll(); }

  void Union(const BytecodeLivenessState& other) {
    bit_vector_.Union(other.bit_vector_);
  }

  bool UnionIsChanged(const BytecodeLivenessState& other) {
    return bit_vector_.UnionIsChanged(other.bit_vector_);
  }

  void CopyFrom(const BytecodeLivenessState& other) {
    bit_vector_.CopyFrom(other.bit_vector_);
  }

  int register_count() const { return bit_vector_.length() - 1; }

  // Number of live values, including the accumulator.
  int live_value_count() const { return bit_vector_.Count(); }

  Iterator begin() const { return Iterator(*this, Iterator::kStartTag); }

  Iterator end() const { return Iterator(*this, Iterator::kEndTag); }

 private:
  BitVector bit_vector_;
};

// Every instruction owns its input state. The output usually aliases the
// following input, but branches and exception edges can require a separate
// state. Records cannot move after construction because of these aliases.
struct BytecodeLiveness {
  BytecodeLiveness(BytecodeLivenessState* output, Zone* zone)
      : in(*output, zone), out(output) {}

  BytecodeLivenessState in;
  BytecodeLivenessState* out;
};

class V8_EXPORT_PRIVATE BytecodeLivenessMap {
 public:
  BytecodeLivenessMap(int byte_length, int instruction_count, Zone* zone)
      : index_by_offset_(zone->AllocateVector<int>(byte_length + 1)),
        entries_(zone->AllocateVector<BytecodeLiveness>(instruction_count)) {
    // Interior operand bytes have no control-flow state. Use a sentinel
    // for them and reserve one index for the graph builder's inline exit.
    std::fill(index_by_offset_.begin(), index_by_offset_.end(), -1);
    index_by_offset_[byte_length] = instruction_count;
  }

  int TargetIndex(uint32_t offset) const {
    CHECK_LT(offset, index_by_offset_.size());
    const int index = index_by_offset_[offset];
    CHECK_LE(static_cast<uint32_t>(index), entries_.size());
    return index;
  }

  // The initial backwards pass visits each instruction exactly once. Store
  // the record by instruction index, leaving only an index per byte for
  // random lookups from jump targets and graph builders.
  BytecodeLiveness& InsertNewLiveness(int offset, int index,
                                      BytecodeLivenessState* out, Zone* zone) {
    DCHECK_EQ(index_by_offset_[offset], -1);
    DCHECK_LT(static_cast<size_t>(index), entries_.size());
    DCHECK_NOT_NULL(out);
    index_by_offset_[offset] = index;
    return *std::construct_at(entries_.begin() + index, out, zone);
  }

  BytecodeLiveness& GetByIndex(int index) { return entries_[index]; }
  BytecodeLiveness& GetLiveness(int offset) {
    return GetByIndex(index_by_offset_[offset]);
  }
  const BytecodeLiveness& GetLiveness(int offset) const {
    return entries_[index_by_offset_[offset]];
  }

  const BytecodeLivenessState* GetInLiveness(int offset) const {
    return &GetLiveness(offset).in;
  }

  const BytecodeLivenessState* GetOutLiveness(int offset) const {
    return GetLiveness(offset).out;
  }

 private:
  base::Vector<int> index_by_offset_;
  base::Vector<BytecodeLiveness> entries_;
};

V8_EXPORT_PRIVATE std::string ToString(const BytecodeLivenessState& liveness);

}  // namespace compiler
}  // namespace internal
}  // namespace v8

#endif  // V8_COMPILER_BYTECODE_LIVENESS_MAP_H_
