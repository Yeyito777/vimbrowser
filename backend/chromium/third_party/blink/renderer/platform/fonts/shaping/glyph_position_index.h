// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_GLYPH_POSITION_INDEX_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_GLYPH_POSITION_INDEX_H_

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <optional>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "third_party/blink/renderer/platform/fonts/shaping/glyph_data.h"
#include "third_party/blink/renderer/platform/geometry/layout_unit.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"

namespace blink {

// Maps between characters and positions in a single left-to-right run using the
// run's own glyphs. The only additional data are checkpoints: the glyph of
// every 8th character and the sum of the advances before it. The advances are
// fixed-point numbers, so that continuing from a checkpoint has the same result
// as adding up all of them.
//
// Every glyph must be for a later character than the glyph before it.
// Characters without a glyph, such as the "i" in a "fi" ligature, have the
// position of the glyph before them, and are not safe to break before.
//
// All offsets are relative to the start of the run.
class GlyphPositionIndex {
  STACK_ALLOCATED();

 public:
  static constexpr unsigned kCharactersPerCheckpoint = 8;

  struct Checkpoint {
    DISALLOW_NEW();
    LayoutUnit Position() const {
      return InlineLayoutUnit::FromRawValue(raw_position).ToCeil<LayoutUnit>();
    }
    // The sum of up to `kMaxGlyphs` 32-bit advances in the same unit.
    int64_t raw_position : 48;
    uint64_t glyph_index : 16;
  };
  static_assert(sizeof(Checkpoint) == 8);
  static_assert(HarfBuzzRunGlyphData::kMaxGlyphs <= 1 << 15);

  static constexpr size_t NumCheckpoints(unsigned num_characters) {
    // The first character always has the first glyph.
    return num_characters ? (num_characters - 1) / kCharactersPerCheckpoint : 0;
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
    size_t next_checkpoint = 0;
    unsigned checkpoint_character = kCharactersPerCheckpoint;
    Checkpoint current = {0, 0};
    int64_t total_advance = 0;
    // Adds the checkpoints of characters before `end` from the current glyph.
    auto add_checkpoints = [&](unsigned end) {
      for (; checkpoint_character < end;
           checkpoint_character += kCharactersPerCheckpoint) {
        checkpoints[next_checkpoint++] = current;
      }
    };
    unsigned next_character_index = 0;
    uint16_t glyph_index = 0;
    for (const HarfBuzzRunGlyphData& glyph : glyphs) {
      const unsigned character_index = glyph.character_index;
      const int32_t advance = glyph.advance.RawValue();
      // Positions must be in ascending order for searching.
      if (character_index < next_character_index || advance < 0 ||
          character_index >= num_characters) {
        return std::nullopt;
      }
      add_checkpoints(character_index);
      current.raw_position = total_advance;
      current.glyph_index = glyph_index++;
      total_advance += advance;
      next_character_index = character_index + 1;
    }
    add_checkpoints(num_characters);
    return InlineLayoutUnit::FromRawValue(total_advance);
  }

  LayoutUnit PositionForOffset(unsigned offset) const {
    return Find(offset).Position();
  }

  // Returns the last character whose position is not after `x`.
  unsigned OffsetForPosition(LayoutUnit x) const {
    DCHECK_GE(x, LayoutUnit());
    const auto after =
        std::upper_bound(checkpoints_.begin(), checkpoints_.end(), x,
                         [](LayoutUnit x, const Checkpoint& checkpoint) {
                           return x < checkpoint.Position();
                         });
    const Checkpoint checkpoint =
        GetCheckpoint(static_cast<size_t>(after - checkpoints_.begin()));
    int64_t raw_position = checkpoint.raw_position;
    // The position of the next checkpoint, if any, is known to be after `x`.
    for (size_t i = checkpoint.glyph_index; i + 1 < glyphs_.size(); ++i) {
      raw_position += glyphs_[i].advance.RawValue();
      if (InlineLayoutUnit::FromRawValue(raw_position).ToCeil<LayoutUnit>() >
          x) {
        return glyphs_[i + 1].character_index - 1;
      }
    }
    return num_characters_ - 1;
  }

  // Returns the first character at or after `offset` that is safe to break
  // before, or the end of the run.
  unsigned NextSafeToBreakOffset(unsigned offset) const {
    for (const HarfBuzzRunGlyphData& glyph :
         glyphs_.subspan(size_t{Find(offset).glyph_index})) {
      if (glyph.IsSafeToBreakBefore() && glyph.character_index >= offset) {
        return glyph.character_index;
      }
    }
    return num_characters_;
  }

  // Returns the last character at or before `offset` that is safe to break
  // before, or the start of the run.
  unsigned PreviousSafeToBreakOffset(unsigned offset) const {
    for (size_t i = Find(offset).glyph_index; i; --i) {
      if (glyphs_[i].IsSafeToBreakBefore()) {
        return glyphs_[i].character_index;
      }
    }
    return 0;
  }

 private:
  Checkpoint GetCheckpoint(size_t index) const {
    return index ? checkpoints_[index - 1] : Checkpoint{0, 0};
  }

  // Returns the last glyph that is not for a character after `offset`.
  Checkpoint Find(unsigned offset) const {
    DCHECK_LT(offset, num_characters_);
    const Checkpoint start = GetCheckpoint(offset / kCharactersPerCheckpoint);
    int64_t raw_position = start.raw_position;
    size_t index = start.glyph_index;
    while (index + 1 < glyphs_.size() &&
           glyphs_[index + 1].character_index <= offset) {
      raw_position += glyphs_[index].advance.RawValue();
      ++index;
    }
    return {raw_position, index};
  }

  const base::span<const HarfBuzzRunGlyphData> glyphs_;
  const base::span<const Checkpoint> checkpoints_;
  const unsigned num_characters_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_FONTS_SHAPING_GLYPH_POSITION_INDEX_H_
