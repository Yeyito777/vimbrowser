// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_GLYPH_POSITION_INDEX_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_GLYPH_POSITION_INDEX_H_

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <bit>
#include <optional>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "third_party/blink/renderer/platform/fonts/shaping/glyph_data.h"
#include "third_party/blink/renderer/platform/geometry/layout_unit.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"

namespace blink {

// Returns the index of the first of `glyphs` at or after `first` that is not
// for a character before `character_index`, or the number of glyphs. The
// characters of the glyphs must be in ascending order, but may repeat or be
// missing.
//
// This is a binary search that tries the likely result first, where every
// character has one glyph except for some ligatures.
inline size_t LowerBoundGlyph(base::span<const HarfBuzzRunGlyphData> glyphs,
                              size_t first,
                              unsigned character_index) {
  if (first >= glyphs.size() ||
      glyphs.back().character_index < character_index) {
    return glyphs.size();
  }
  const unsigned first_character_index = glyphs[first].character_index;
  if (character_index <= first_character_index) {
    return first;
  }
  size_t guess = std::min(first + (character_index - first_character_index),
                          glyphs.size() - 1);
  if (glyphs[guess].character_index > character_index) {
    // Go back by the number of characters that it is too far.
    const size_t distance = glyphs[guess].character_index - character_index;
    guess = guess - first > distance ? guess - distance : first + 1;
  }
  if (glyphs[guess].character_index >= character_index &&
      glyphs[guess - 1].character_index < character_index) [[likely]] {
    return guess;
  }
  const auto after_first = glyphs.subspan(first);
  return first + static_cast<size_t>(
                     std::lower_bound(after_first.begin(), after_first.end(),
                                      character_index,
                                      [](const HarfBuzzRunGlyphData& glyph,
                                         unsigned character_index) {
                                        return glyph.character_index <
                                               character_index;
                                      }) -
                     after_first.begin());
}

// Maps between characters and positions in a single left-to-right run using the
// run's own glyphs. The only additional data are checkpoints for blocks of
// eight characters: the glyph of the first one, the sum of the advances before
// it, and which of the others have a glyph. The advances are fixed-point
// numbers, so that continuing from a checkpoint has the same result as adding
// up all of them.
//
// Every glyph must be for a later character than the glyph before it.
// Characters without a glyph, such as the "i" in a "fi" ligature, have the
// position of the glyph before them, and are not safe to break before.
//
// Line breaking looks up places that are hard to predict. Lookups therefore
// compute with whole blocks instead of looping until they find a character.
//
// All offsets are relative to the start of the run.
class GlyphPositionIndex {
  STACK_ALLOCATED();

 public:
  static constexpr unsigned kBlockSize = 8;

  struct Checkpoint {
    DISALLOW_NEW();
    static constexpr unsigned kPositionBits = 40;

    // In units of `InlineLayoutUnit`.
    uint64_t raw_position : kPositionBits;
    uint64_t glyph_index : 16;
    // Bit N is set if character N of the block, except the first, has a glyph.
    uint64_t has_glyph : kBlockSize;
  };
  static_assert(sizeof(Checkpoint) == 8);
  static_assert(HarfBuzzRunGlyphData::kMaxGlyphs <= 1 << 16);

  static constexpr size_t NumCheckpoints(unsigned num_characters) {
    return (size_t{num_characters} + kBlockSize - 1) / kBlockSize;
  }

  GlyphPositionIndex(base::span<const HarfBuzzRunGlyphData> glyphs,
                     base::span<const Checkpoint> checkpoints,
                     unsigned num_characters)
      : glyphs_(glyphs),
        checkpoints_(checkpoints),
        num_characters_(num_characters) {}

  // Computes `checkpoints` and returns the total advance, or returns `nullopt`
  // if this class can't be used for `glyphs`.
  static std::optional<InlineLayoutUnit> ComputeCheckpoints(
      base::span<const HarfBuzzRunGlyphData> glyphs,
      unsigned num_characters,
      base::span<Checkpoint> checkpoints) {
    DCHECK_EQ(checkpoints.size(), NumCheckpoints(num_characters));
    if (glyphs.empty() || glyphs.size() > HarfBuzzRunGlyphData::kMaxGlyphs ||
        glyphs.front().character_index ||
        glyphs.back().character_index >= num_characters) {
      return std::nullopt;
    }
    Checkpoint current = {0, 0, 0};
    unsigned has_glyph = 0;
    size_t block = 0;
    uint64_t total_advance = 0;
    uint64_t previous_position = 0;
    unsigned next_character_index = 0;
    size_t glyph_index = 0;
    for (const HarfBuzzRunGlyphData& glyph : glyphs) {
      const unsigned character_index = glyph.character_index;
      const int32_t advance = glyph.advance.RawValue();
      // Positions must be in ascending order for searching.
      if (character_index < next_character_index || advance < 0 ||
          character_index >= num_characters) {
        return std::nullopt;
      }
      while (character_index / kBlockSize > block) {
        current.has_glyph = has_glyph;
        checkpoints[block++] = current;
        // The first character may only have the glyph before it.
        const bool is_own = character_index == block * kBlockSize;
        current.raw_position = is_own ? total_advance : previous_position;
        current.glyph_index = is_own ? glyph_index : glyph_index - 1;
        has_glyph = 0;
      }
      if (const unsigned index_in_block = character_index % kBlockSize) {
        has_glyph |= 1u << index_in_block;
      }
      previous_position = total_advance;
      total_advance += static_cast<uint32_t>(advance);
      next_character_index = character_index + 1;
      ++glyph_index;
    }
    if (total_advance >> Checkpoint::kPositionBits) {
      return std::nullopt;
    }
    current.has_glyph = has_glyph;
    checkpoints[block++] = current;
    for (; block < checkpoints.size(); ++block) {
      checkpoints[block] = {previous_position, glyph_index - 1, 0};
    }
    return InlineLayoutUnit::FromRawValue(static_cast<int64_t>(total_advance));
  }

  LayoutUnit PositionForOffset(unsigned offset) const {
    const Checkpoint checkpoint = checkpoints_[offset / kBlockSize];
    const size_t count = NumGlyphsAfterFirst(checkpoint, offset);
    const auto glyphs = glyphs_.subspan(size_t{checkpoint.glyph_index});
    uint64_t raw_position = checkpoint.raw_position;
    if (glyphs.size() >= kBlockSize) [[likely]] {
      const auto block = glyphs.template first<kBlockSize>();
      for (size_t i = 0; i < kBlockSize; ++i) {
        raw_position += i < count ? RawAdvance(block[i]) : 0;
      }
    } else {
      for (const HarfBuzzRunGlyphData& glyph : glyphs.first(count)) {
        raw_position += RawAdvance(glyph);
      }
    }
    return InlineLayoutUnit::FromRawValue(static_cast<int64_t>(raw_position))
        .template ToCeil<LayoutUnit>();
  }

  // Returns the last character whose position is not after `x`.
  unsigned OffsetForPosition(LayoutUnit x) const {
    DCHECK_GE(x, LayoutUnit());
    // A position rounded up to a `LayoutUnit` is after `x` if and only if the
    // exact position is.
    const uint64_t raw_x =
        static_cast<uint64_t>(x.RawValue())
        << (InlineLayoutUnit::kFractionalBits - LayoutUnit::kFractionalBits);
    // Find the last checkpoint that is not after `x`. The first one never is.
    size_t low = 0;
    for (size_t size = checkpoints_.size(); size > 1;) {
      const size_t half = size / 2;
      low += checkpoints_[low + half].raw_position <= raw_x ? half : 0;
      size -= half;
    }
    const Checkpoint checkpoint = checkpoints_[low];
    const auto glyphs = glyphs_.subspan(size_t{checkpoint.glyph_index});
    uint64_t raw_position = checkpoint.raw_position;
    // Count the glyphs not after `x`. The next checkpoint, if any, is after it,
    // and has one of the next `kBlockSize` glyphs.
    size_t next = 1;
    if (glyphs.size() > kBlockSize) [[likely]] {
      for (const HarfBuzzRunGlyphData& glyph :
           glyphs.template first<kBlockSize>()) {
        raw_position += RawAdvance(glyph);
        next += raw_position <= raw_x ? 1 : 0;
      }
    } else {
      for (; next < glyphs.size(); ++next) {
        raw_position += RawAdvance(glyphs[next - 1]);
        if (raw_position > raw_x) {
          break;
        }
      }
    }
    return (next < glyphs.size() ? glyphs[next].character_index
                                 : num_characters_) -
           1;
  }

  // Returns the first character at or after `offset` that is safe to break
  // before, or the end of the run.
  unsigned NextSafeToBreakOffset(unsigned offset) const {
    for (const HarfBuzzRunGlyphData& glyph :
         glyphs_.subspan(GlyphForOffset(offset))) {
      if (glyph.IsSafeToBreakBefore() && glyph.character_index >= offset) {
        return glyph.character_index;
      }
    }
    return num_characters_;
  }

  // Returns the last character at or before `offset` that is safe to break
  // before, or the start of the run.
  unsigned PreviousSafeToBreakOffset(unsigned offset) const {
    for (size_t i = GlyphForOffset(offset); i; --i) {
      if (glyphs_[i].IsSafeToBreakBefore()) {
        return glyphs_[i].character_index;
      }
    }
    return 0;
  }

 private:
  static uint32_t RawAdvance(const HarfBuzzRunGlyphData& glyph) {
    // `ComputeCheckpoints` accepts no negative advances.
    return static_cast<uint32_t>(glyph.advance.RawValue());
  }

  // The number of glyphs after the first one of the block, up to `offset`.
  static size_t NumGlyphsAfterFirst(Checkpoint checkpoint, unsigned offset) {
    const unsigned up_to_offset = (2u << (offset % kBlockSize)) - 1;
    return static_cast<size_t>(std::popcount(
        static_cast<unsigned>(checkpoint.has_glyph) & up_to_offset));
  }

  // Returns the last glyph that is not for a character after `offset`.
  size_t GlyphForOffset(unsigned offset) const {
    const Checkpoint checkpoint = checkpoints_[offset / kBlockSize];
    return checkpoint.glyph_index + NumGlyphsAfterFirst(checkpoint, offset);
  }

  const base::span<const HarfBuzzRunGlyphData> glyphs_;
  const base::span<const Checkpoint> checkpoints_;
  const unsigned num_characters_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_GLYPH_POSITION_INDEX_H_
