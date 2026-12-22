/*
 * Copyright (c) 2012 Google Inc. All rights reserved.
 * Copyright (C) 2013 BlackBerry Limited. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *     * Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following disclaimer
 * in the documentation and/or other materials provided with the
 * distribution.
 *     * Neither the name of Google Inc. nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_SHAPE_RESULT_RUN_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_SHAPE_RESULT_RUN_H_

#include <hb.h>

#include <algorithm>
#include <memory>
#include <type_traits>

#include "base/check_op.h"
#include "base/gtest_prod_util.h"
#include "base/types/pass_key.h"
#include "third_party/blink/renderer/platform/fonts/shaping/glyph_data.h"
#include "third_party/blink/renderer/platform/fonts/shaping/glyph_data_range.h"
#include "third_party/blink/renderer/platform/fonts/shaping/glyph_index_result.h"
#include "third_party/blink/renderer/platform/fonts/shaping/glyph_offset_iterator.h"
#include "third_party/blink/renderer/platform/fonts/shaping/shape_result.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"

namespace blink {

class SimpleFontData;

struct PLATFORM_EXPORT ShapeResultRun final
    : public GarbageCollected<ShapeResultRun> {
 public:
  using PassKey = base::PassKey<ShapeResultRun>;

  static ShapeResultRun* Create(const SimpleFontData* font,
                                hb_direction_t dir,
                                CanvasRotationInVertical rotation,
                                hb_script_t script,
                                unsigned start_index,
                                unsigned num_glyphs,
                                unsigned num_characters) {
    // LimitNumGlyphs can shorten the run further at a cluster boundary.
    num_glyphs = std::min(num_glyphs, HarfBuzzRunGlyphData::kMaxGlyphs);
    return MakeGarbageCollected<ShapeResultRun>(
        AdditionalBytes(num_glyphs * sizeof(HarfBuzzRunGlyphData)), PassKey(),
        font, dir, rotation, script, start_index, num_glyphs, num_characters);
  }

  ShapeResultRun* Clone() const {
    return MakeGarbageCollected<ShapeResultRun>(
        AdditionalBytes(NumGlyphs() * sizeof(HarfBuzzRunGlyphData)), PassKey(),
        *this);
  }

  ShapeResultRun(PassKey key,
                 const SimpleFontData* font,
                 hb_direction_t dir,
                 CanvasRotationInVertical canvas_rotation,
                 hb_script_t script,
                 unsigned start_index,
                 unsigned num_glyphs,
                 unsigned num_characters)
      : font_data_(const_cast<SimpleFontData*>(font)),
        start_index_(start_index),
        num_characters_(num_characters),
        width_(0.0f),
        script_(script),
        hb_direction_(dir),
        canvas_rotation_(canvas_rotation),
        glyph_data_(key, num_glyphs) {}

  ShapeResultRun(PassKey key, const ShapeResultRun& other)
      : font_data_(other.font_data_),
        graphemes_(other.graphemes_),
        start_index_(other.start_index_),
        num_characters_(other.num_characters_),
        width_(other.width_),
        script_(other.script_),
        hb_direction_(other.hb_direction_),
        canvas_rotation_(other.canvas_rotation_),
        glyph_data_(key, other.glyph_data_) {}

  ShapeResultRun(const ShapeResultRun&) = delete;
  ShapeResultRun& operator=(const ShapeResultRun&) = delete;

  void Trace(Visitor* visitor) const {
    visitor->Trace(glyph_data_);
    visitor->Trace(font_data_);
    visitor->Trace(graphemes_);
  }

  unsigned NumCharacters() const { return num_characters_; }
  float Width() const { return width_; }
  unsigned NumGlyphs() const { return glyph_data_.size(); }
  bool HasLigatures() const { return NumGlyphs() < num_characters_; }
  hb_direction_t HbDirection() const {
    return static_cast<hb_direction_t>(hb_direction_);
  }
  bool IsLtr() const { return HB_DIRECTION_IS_FORWARD(HbDirection()); }
  bool IsRtl() const { return HB_DIRECTION_IS_BACKWARD(HbDirection()); }
  bool IsHorizontal() const {
    return HB_DIRECTION_IS_HORIZONTAL(HbDirection());
  }
  CanvasRotationInVertical CanvasRotation() const { return canvas_rotation_; }
  unsigned NextSafeToBreakOffset(unsigned) const;
  unsigned PreviousSafeToBreakOffset(unsigned) const;
  float XPositionForVisualOffset(unsigned, AdjustMidCluster) const;
  float XPositionForOffset(unsigned, AdjustMidCluster) const;
  void CharacterIndexForXPosition(float,
                                  BreakGlyphsOption,
                                  GlyphIndexResult*) const;
  void LimitNumGlyphs(unsigned start_glyph,
                      unsigned* num_glyphs_in_out,
                      unsigned* num_glyphs_removed_out,
                      const bool is_ltr,
                      const hb_glyph_info_t* glyph_infos);

  unsigned StartIndex() const { return start_index_; }
  unsigned GlyphToCharacterIndex(unsigned i) const {
    return start_index_ + glyph_data_[i].character_index;
  }

  unsigned NumGraphemes(unsigned start, unsigned end) const;

  // For memory reporting.
  size_t ByteSize() const { return sizeof(*this) + glyph_data_.PayloadBytes(); }

  // Find the range of HarfBuzzRunGlyphData for the specified character index
  // range. This function uses binary search twice, hence O(2 log n).
  GlyphDataRange FindGlyphDataRange(unsigned start_character_index,
                                    unsigned end_character_index) const {
    GlyphDataRange range = GetGlyphDataRange().FindGlyphDataRange(
        IsRtl(), start_character_index, end_character_index);
    return range;
  }

  // Creates a new ShapeResultRun instance representing a subset of the current
  // run. Returns |nullptr| if there are no glyphs in the specified range.
  ShapeResultRun* CreateSubRun(unsigned start, unsigned end) {
    DCHECK(end > start);
    unsigned number_of_characters = std::min(end - start, num_characters_);
    auto glyphs = FindGlyphDataRange(start, end);
    const unsigned number_of_glyphs = glyphs.size();
    if (!number_of_glyphs) [[unlikely]] {
      return nullptr;
    }

    auto* run = ShapeResultRun::Create(
        font_data_.Get(), HbDirection(), canvas_rotation_, script_,
        start_index_ + start, number_of_glyphs, number_of_characters);

    run->glyph_data_.CopyFromRange(glyphs);

    InlineLayoutUnit total_advance;
    for (HarfBuzzRunGlyphData& glyph_data : run->glyph_data_) {
      glyph_data.character_index -= start;
      total_advance += glyph_data.advance;
    }

    run->width_ = total_advance;
    run->num_characters_ = number_of_characters;

    return run;
  }

  // Returns new |ShapeResultRun| if |this| and |other| are merged. Otherwise
  // returns null.
  ShapeResultRun* MergeIfPossible(const ShapeResultRun& other) const {
    if (!CanMerge(other)) {
      return nullptr;
    }
    DCHECK_LT(start_index_, other.start_index_);
    auto* run = ShapeResultRun::Create(
        font_data_.Get(), HbDirection(), canvas_rotation_, script_,
        start_index_, glyph_data_.size() + other.glyph_data_.size(),
        num_characters_ + other.num_characters_);
    // Note: We populate |graphemes_| on demand, e.g. hit testing.
    const int index_adjust = other.start_index_ - start_index_;
    if (IsRtl()) [[unlikely]] {
      run->glyph_data_.CopyFrom(other.glyph_data_, glyph_data_);
      auto* const end =
          UNSAFE_TODO(run->glyph_data_.begin() + other.glyph_data_.size());
      for (auto* it = run->glyph_data_.begin(); it < end; UNSAFE_TODO(++it)) {
        it->character_index += index_adjust;
      }
    } else {
      run->glyph_data_.CopyFrom(glyph_data_, other.glyph_data_);
      auto* const end = run->glyph_data_.end();
      for (auto* it =
               UNSAFE_TODO(run->glyph_data_.begin() + glyph_data_.size());
           it < end; UNSAFE_TODO(++it)) {
        it->character_index += index_adjust;
      }
    }
    run->width_ = width_ + other.width_;
    return run;
  }

  // Returns true if |other| can be merged at end of |this|.
  bool CanMerge(const ShapeResultRun& other) const {
    return start_index_ + num_characters_ == other.start_index_ &&
           canvas_rotation_ == other.canvas_rotation_ &&
           font_data_ == other.font_data_ &&
           hb_direction_ == other.hb_direction_ && script_ == other.script_ &&
           glyph_data_.size() + other.glyph_data_.size() <
               HarfBuzzRunGlyphData::kMaxCharacterIndex + 1;
  }

  void ExpandRangeToIncludePartialGlyphs(int offset, int* from, int* to) const {
    int end = offset + num_characters_;
    int start;

    if (IsLtr()) {
      start = offset + num_characters_;
      for (unsigned i = 0; i < glyph_data_.size(); ++i) {
        int index = offset + glyph_data_[i].character_index;
        if (start == index) {
          continue;
        }
        end = index;
        if (end > *from && start < *to) {
          *from = std::min(*from, start);
          *to = std::max(*to, end);
        }
        end = offset + num_characters_;
        start = index;
      }
    } else {
      start = offset + num_characters_;
      for (unsigned i = 0; i < glyph_data_.size(); ++i) {
        int index = offset + glyph_data_[i].character_index;
        if (start == index) {
          continue;
        }
        if (end > *from && start < *to) {
          *from = std::min(*from, start);
          *to = std::max(*to, end);
        }
        end = start;
        start = index;
      }
    }

    if (end > *from && start < *to) {
      *from = std::min(*from, start);
      *to = std::max(*to, end);
    }
  }

  // Common signatures with RunInfoPart, to templatize algorithms.
  const ShapeResultRun* GetRunInfo() const { return this; }
  const GlyphDataRange GetGlyphDataRange() const {
    return GlyphDataRange{*this};
  }
  unsigned OffsetToRunStartIndex() const { return 0; }

  // Collection of |HarfBuzzRunGlyphData| with optional glyph offset
  class GlyphDataCollection final {
    DISALLOW_NEW();

   public:
    GlyphDataCollection(PassKey, unsigned size) : size_(size) {
      std::uninitialized_value_construct_n(begin(), size_);
    }

    GlyphDataCollection(PassKey, const GlyphDataCollection& other)
        : size_(other.size_) {
      std::uninitialized_copy_n(other.begin(), size_, begin());
      if (other.HasNonZeroOffsets()) {
        AllocateOffsets();
        std::ranges::copy(other.Offsets(), offsets_->begin());
      }
    }

    GlyphDataCollection(const GlyphDataCollection&) = delete;
    GlyphDataCollection& operator=(const GlyphDataCollection&) = delete;

    unsigned size() const { return size_; }
    bool IsEmpty() const { return size_ == 0; }

    HarfBuzzRunGlyphData& operator[](unsigned index) { return Glyphs()[index]; }
    const HarfBuzzRunGlyphData& operator[](unsigned index) const {
      return Glyphs()[index];
    }
    const HarfBuzzRunGlyphData& front() const { return Glyphs().front(); }
    HarfBuzzRunGlyphData& back() { return Glyphs().back(); }
    const HarfBuzzRunGlyphData& back() const { return Glyphs().back(); }

    bool HasNonZeroOffsets() const { return !!offsets_; }

    size_t PayloadBytes() const {
      return size_ * sizeof(HarfBuzzRunGlyphData) +
             (offsets_
                  ? sizeof(*offsets_) + sizeof(GlyphOffset) * offsets_->size()
                  : 0);
    }

    base::span<const GlyphOffset> Offsets() const {
      return offsets_ ? base::span<const GlyphOffset>(*offsets_)
                      : base::span<const GlyphOffset>();
    }

    template <bool has_non_zero_glyph_offsets>
    GlyphOffsetIterator<has_non_zero_glyph_offsets> GetOffsets() const {
      return GlyphOffsetIterator<has_non_zero_glyph_offsets>(Offsets());
    }

    // The caller adjusts each glyph's character index after merging.
    void CopyFrom(const GlyphDataCollection& first,
                  const GlyphDataCollection& second) {
      CHECK_EQ(size(), first.size() + second.size());
      Glyphs().first(first.size()).copy_from(first.Glyphs());
      Glyphs().subspan(first.size()).copy_from(second.Glyphs());
      if (first.offsets_ || second.offsets_) {
        AllocateOffsets();
        base::span<GlyphOffset> offsets(*offsets_);
        if (first.offsets_) {
          offsets.first(first.size()).copy_from(first.Offsets());
        }
        if (second.offsets_) {
          offsets.subspan(first.size()).copy_from(second.Offsets());
        }
      }
    }

    void CopyFromRange(const GlyphDataRange& range) {
      Glyphs().copy_from(range.Glyphs());
      if (!range.HasOffsets() || range.IsEmpty()) {
        offsets_.Clear();
      } else {
        AllocateOffsets();
        base::span<GlyphOffset>(*offsets_).copy_from(range.Offsets());
      }
    }

    void AddOffsetHeightAt(unsigned index, float delta) {
      DCHECK_NE(delta, 0.0f);
      AllocateOffsetsIfNeeded();
      (*offsets_)[index].set_y((*offsets_)[index].y() + delta);
    }

    void AddOffsetWidthAt(unsigned index, float delta) {
      DCHECK_NE(delta, 0.0f);
      AllocateOffsetsIfNeeded();
      (*offsets_)[index].set_x((*offsets_)[index].x() + delta);
    }

    void SetOffsetAt(unsigned index, GlyphOffset offset) {
      if (!HasNonZeroOffsets()) {
        if (offset.IsZero()) {
          return;
        }
        AllocateOffsets();
      }
      (*offsets_)[index] = offset;
    }

    // Vector<HarfBuzzRunGlyphData> like functions
    using iterator = HarfBuzzRunGlyphData*;
    using const_iterator = const HarfBuzzRunGlyphData*;
    iterator begin() { return glyphs_; }
    // SAFETY: size() is bounded by the allocation made in Create or Clone.
    iterator end() { return UNSAFE_BUFFERS(glyphs_ + size()); }
    const_iterator begin() const { return glyphs_; }
    const_iterator end() const { return UNSAFE_BUFFERS(glyphs_ + size()); }

    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;
    reverse_iterator rbegin() { return std::make_reverse_iterator(end()); }
    reverse_iterator rend() { return std::make_reverse_iterator(begin()); }
    const_reverse_iterator rbegin() const {
      return std::make_reverse_iterator(end());
    }
    const_reverse_iterator rend() const {
      return std::make_reverse_iterator(begin());
    }

    void Reverse() {
      std::ranges::reverse(*this);
      if (offsets_) {
        offsets_->Reverse();
      }
    }

    void Shrink(unsigned new_size) {
      DCHECK_GE(new_size, 1u);
      // Note: To follow Vector<T>::Shrink(), we accept |new_size == size()|
      if (new_size == size()) {
        return;
      }
      CHECK_LT(new_size, size());
      size_ = new_size;
      if (offsets_) {
        offsets_->Shrink(new_size);
      }
    }

#if DCHECK_IS_ON()
    bool operator==(const GlyphDataCollection& other) const {
      return Offsets() == other.Offsets() &&
             std::ranges::equal(
                 Glyphs(), other.Glyphs(), [](const auto& a, const auto& b) {
                   return a.glyph == b.glyph &&
                          a.character_index == b.character_index &&
                          a.unsafe_to_break_before ==
                              b.unsafe_to_break_before &&
                          a.advance == b.advance;
                 });
    }
#endif

    void Trace(Visitor* visitor) const { visitor->Trace(offsets_); }

   private:
    void AllocateOffsets() {
      DCHECK_GE(size(), 1u);
      DCHECK(!HasNonZeroOffsets());
      offsets_ = MakeGarbageCollected<GCedHeapVector<GlyphOffset>>(size());
    }

    void AllocateOffsetsIfNeeded() {
      if (!HasNonZeroOffsets()) {
        AllocateOffsets();
      }
    }

    base::span<HarfBuzzRunGlyphData> Glyphs() {
      // SAFETY: Create and Clone allocate the initial size in trailing storage.
      // Shrink only reduces the number of live glyphs.
      return UNSAFE_BUFFERS(base::span(glyphs_, size_));
    }
    base::span<const HarfBuzzRunGlyphData> Glyphs() const {
      return UNSAFE_BUFFERS(base::span(glyphs_, size_));
    }

    unsigned size_;
    // Most horizontal runs have no per-glyph offsets.
    Member<GCedHeapVector<GlyphOffset>> offsets_;
    HarfBuzzRunGlyphData glyphs_[0];
  };

#if DCHECK_IS_ON()
  bool operator==(const ShapeResultRun& other) const {
    // We can't check that `script_` is the same due to our 8-bit string
    // optimization for segmentation. See: `InlineNode::SegmentScriptRuns`.
    // Allow HB_SCRIPT_COMMON and HB_SCRIPT_LATIN to be equivalent.
    const bool script_equivalent = ([&]() {
      if (script_ == other.script_) {
        return true;
      }
      if (script_ == HB_SCRIPT_COMMON && other.script_ == HB_SCRIPT_LATIN) {
        return true;
      }
      if (script_ == HB_SCRIPT_LATIN && other.script_ == HB_SCRIPT_COMMON) {
        return true;
      }
      return false;
    })();

    return glyph_data_ == other.glyph_data_ && font_data_ == other.font_data_ &&
           base::ValuesEquivalent(graphemes_, other.graphemes_) &&
           start_index_ == other.start_index_ &&
           num_characters_ == other.num_characters_ && width_ == other.width_ &&
           script_equivalent && hb_direction_ == other.hb_direction_ &&
           canvas_rotation_ == other.canvas_rotation_;
  }

  void CheckConsistency() const {
    for (const HarfBuzzRunGlyphData& glyph : glyph_data_) {
      DCHECK_LT(glyph.character_index, num_characters_);
    }
  }
#endif

 private:
  friend class GlyphDataRange;
  friend class HarfBuzzShaper;
  friend class ShapeResult;
  friend class ShapeResultCursor;
  friend class ShapeResultTest;
  friend class ShapeResultTestInfo;
  friend class ShapeResultView;
  friend class ShapeResultRunTest;
  FRIEND_TEST_ALL_PREFIXES(GlyphDataRangeTest, Data);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultCursorTest, Ltr);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultCursorTest, Rtl);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultRunTest, GlyphDataCopyConstructor);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultRunTest, GlyphDataCopyFromRange);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultRunTest, GlyphDataReverse);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultRunTest, GlyphDataAddOffsetHeightAt);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultRunTest, GlyphDataAddOffsetWidthAt);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultRunTest, GlyphDataSetAt);
  FRIEND_TEST_ALL_PREFIXES(ShapeResultRunTest, GlyphDataShrink);

  Member<SimpleFontData> font_data_;

  // graphemes_[i] is the number of graphemes up to (and including) the ith
  // character in the run.
  Member<GCedHeapVector<unsigned>> graphemes_;

  unsigned start_index_;
  unsigned num_characters_;
  float width_;

  hb_script_t script_;
  uint8_t hb_direction_;  // hb_direction_t

  // For upright-in-vertical we need to tell the ShapeResultBloberizer to rotate
  // the canvas back 90deg for this ShapeResultRun.
  CanvasRotationInVertical canvas_rotation_;

  // Last: the glyphs are stored immediately after this header.
  GlyphDataCollection glyph_data_;
};

static_assert(std::is_trivially_destructible_v<ShapeResultRun>);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_SHAPE_RESULT_RUN_H_
