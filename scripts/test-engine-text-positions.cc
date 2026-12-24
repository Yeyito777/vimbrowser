// Compares GlyphPositionIndex with a table that has the position and flags of
// every character. See test-engine-text-positions.py.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <vector>

#define EXPECT(condition)                                            \
  do {                                                               \
    if (!(condition)) {                                              \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      exit(1);                                                       \
    }                                                                \
  } while (0)

// What glyph_position_index.h uses of Chromium.
#ifdef NDEBUG
#define DCHECK_OP(a, op, b)
#else
#define DCHECK_OP(a, op, b) EXPECT((a)op(b))
#endif
#define DCHECK_EQ(a, b) DCHECK_OP(a, ==, b)
#define DCHECK_GE(a, b) DCHECK_OP(a, >=, b)
#define DCHECK_LT(a, b) DCHECK_OP(a, <, b)
#define STACK_ALLOCATED() static_assert(true)
#define DISALLOW_NEW() static_assert(true)

namespace base {

// With the bounds checks of the real one.
template <typename T>
class span : public std::span<T> {
 public:
  using std::span<T>::span;
  span(std::span<T> other) : std::span<T>(other) {}
  T& operator[](size_t i) const {
    EXPECT(i < this->size());
    return this->data()[i];
  }
  T& front() const { return (*this)[0]; }
  T& back() const { return (*this)[this->size() - 1]; }
  span subspan(size_t offset, size_t count = std::dynamic_extent) const {
    EXPECT(offset <= this->size());
    EXPECT(count == std::dynamic_extent || count <= this->size() - offset);
    return std::span<T>::subspan(offset, count);
  }
};

}  // namespace base

namespace blink {

template <int bits, typename Storage>
class FixedPoint {
 public:
  static FixedPoint FromRawValue(Storage value) {
    FixedPoint result;
    result.value_ = value;
    return result;
  }
  Storage RawValue() const { return value_; }
  float ToFloat() const { return static_cast<float>(value_) / (1 << bits); }
  template <int other_bits, typename Other>
  FixedPoint& operator+=(const FixedPoint<other_bits, Other>& other) {
    static_assert(bits == other_bits);
    value_ += other.RawValue();
    return *this;
  }
  template <typename Target>
  Target ToCeil() const {
    static_assert(bits == 16);
    const Storage value = (value_ >> 10) + ((value_ & 1023) != 0);
    return Target::FromRawValue(static_cast<int32_t>(std::clamp<Storage>(
        value, std::numeric_limits<int32_t>::min(),
        std::numeric_limits<int32_t>::max())));
  }
  auto operator<=>(const FixedPoint&) const = default;

 private:
  Storage value_ = 0;
};
using LayoutUnit = FixedPoint<6, int32_t>;
using TextRunLayoutUnit = FixedPoint<16, int32_t>;
using InlineLayoutUnit = FixedPoint<16, int64_t>;

struct HarfBuzzRunGlyphData {
  static constexpr unsigned kMaxGlyphs = 1 << 15;
  bool IsSafeToBreakBefore() const { return !unsafe_to_break_before; }
  unsigned glyph : 16;
  unsigned character_index : 15;
  unsigned unsafe_to_break_before : 1;
  TextRunLayoutUnit advance;
};
static_assert(sizeof(HarfBuzzRunGlyphData) == 8);

}  // namespace blink

#include "glyph_position_index.h"

namespace {

using namespace blink;

struct Run {
  std::vector<HarfBuzzRunGlyphData> glyphs;
  unsigned num_characters = 0;

  void Add(unsigned character, bool safe, int advance) {
    glyphs.push_back({7, character, !safe, TextRunLayoutUnit::FromRawValue(advance)});
  }
};

// The full table and its lookups, as ShapeResult has them for other runs.
struct Table {
  explicit Table(const Run& run)
      : positions(run.num_characters), safe(run.num_characters) {
    unsigned next = 0;
    LayoutUnit last;
    for (const auto& glyph : run.glyphs) {
      if (next <= glyph.character_index) {
        for (; next < glyph.character_index; ++next) {
          positions[next] = last;
        }
        last = total.ToCeil<LayoutUnit>();
        positions[next] = last;
        safe[next] = glyph.IsSafeToBreakBefore();
        ++next;
      }
      total += glyph.advance;
    }
    for (; next < run.num_characters; ++next) {
      positions[next] = last;
    }
  }
  unsigned OffsetForPosition(LayoutUnit x) const {
    unsigned low = 0;
    unsigned high = positions.size() - 1;
    while (low <= high) {
      const unsigned middle = low + (high - low) / 2;
      if (positions[middle] <= x &&
          (middle + 1 == positions.size() || positions[middle + 1] > x)) {
        return middle;
      }
      if (x < positions[middle]) {
        high = middle - 1;
      } else {
        low = middle + 1;
      }
    }
    return 0;
  }
  unsigned NextSafeToBreakOffset(unsigned offset) const {
    for (; offset < safe.size(); ++offset) {
      if (safe[offset]) {
        break;
      }
    }
    return offset;
  }
  unsigned PreviousSafeToBreakOffset(unsigned offset) const {
    for (unsigned i = offset + 1; i > 0; --i) {
      if (safe[i - 1]) {
        return i - 1;
      }
    }
    return 0;
  }

  std::vector<LayoutUnit> positions;
  std::vector<uint8_t> safe;
  InlineLayoutUnit total;
};

struct Compact {
  explicit Compact(const Run& run)
      : checkpoints(GlyphPositionIndex::NumCheckpoints(run.num_characters)),
        total(GlyphPositionIndex::ComputeCheckpoints(run.glyphs, run.num_characters,
                                                     checkpoints)),
        index(run.glyphs, checkpoints, run.num_characters) {}

  std::vector<GlyphPositionIndex::Checkpoint> checkpoints;
  std::optional<InlineLayoutUnit> total;
  GlyphPositionIndex index;
};

std::mt19937 generator(15);

unsigned Random(unsigned end) {
  return generator() % end;
}

// Percentages of characters without a glyph, of glyphs that are not safe to
// break before, and of those without an advance.
Run RandomRun(unsigned length, unsigned missing, unsigned unsafe, unsigned empty) {
  Run run;
  run.num_characters = length;
  for (unsigned i = 0; i < length; ++i) {
    if (!i || Random(100) >= missing) {
      run.Add(i, Random(100) >= unsafe,
              Random(100) < empty ? 0 : Random(20 << 16));
    }
  }
  return run;
}

void Compare(const Run& run) {
  const Table table(run);
  const Compact compact(run);
  EXPECT(compact.total && *compact.total == table.total);
  const unsigned length = run.num_characters;
  // Long runs would take too long with every character.
  const unsigned step = length > 1000 ? 37 : 1;
  for (unsigned i = 0; i < length; i += step) {
    EXPECT(compact.index.PositionForOffset(i) == table.positions[i]);
    EXPECT(compact.index.NextSafeToBreakOffset(i) == table.NextSafeToBreakOffset(i));
    EXPECT(compact.index.PreviousSafeToBreakOffset(i) ==
           table.PreviousSafeToBreakOffset(i));
    for (int difference = -1; difference <= 1; ++difference) {
      const int x = table.positions[i].RawValue() + difference;
      if (x >= 0) {
        const auto position = LayoutUnit::FromRawValue(x);
        EXPECT(compact.index.OffsetForPosition(position) ==
               table.OffsetForPosition(position));
      }
    }
  }
}

void TestLookups() {
  for (unsigned length = 1; length <= 70; ++length) {
    for (unsigned missing : {0, 5, 50, 100}) {
      for (unsigned unsafe : {0, 20, 100}) {
        for (unsigned empty : {0, 20, 100}) {
          Compare(RandomRun(length, missing, unsafe, empty));
        }
      }
    }
  }
  for (int i = 0; i < 300; ++i) {
    Compare(RandomRun(1 + Random(1000), Random(30), Random(100), Random(30)));
  }
  // The longest run, wider than the 32 bits of an advance.
  Compare(RandomRun(1 << 15, 0, 10, 0));
  Compare(RandomRun(1 << 15, 10, 10, 10));
}

void TestUnsupported() {
  auto supported = [](unsigned length, std::vector<std::pair<unsigned, int>> glyphs) {
    Run run;
    run.num_characters = length;
    for (auto [character, advance] : glyphs) {
      run.Add(character, true, advance);
    }
    return Compact(run).total.has_value();
  };
  EXPECT(supported(3, {{0, 9}, {1, 0}, {2, 9}}));
  EXPECT(supported(3, {{0, 9}}));
  EXPECT(!supported(3, {}));                          // no glyphs
  EXPECT(!supported(3, {{1, 9}, {2, 9}}));            // none for the first character
  EXPECT(!supported(3, {{0, 9}, {0, 9}, {2, 9}}));    // two for one character
  EXPECT(!supported(3, {{0, 9}, {2, 9}, {1, 9}}));    // not in order
  EXPECT(!supported(3, {{0, 9}, {1, -1}, {2, 9}}));   // moves back
  EXPECT(!supported(3, {{0, 9}, {1, 9}, {3, 9}}));    // past the end
}

// Finds the lines of a paragraph, then the width of each word.
template <typename Lookups>
unsigned BreakText(const Lookups& lookups, unsigned length, int width) {
  unsigned result = 0;
  for (unsigned start = 0; start + 60 < length;) {
    const int x = lookups.Position(start).RawValue();
    const unsigned end = lookups.Offset(LayoutUnit::FromRawValue(x + width));
    result += lookups.Previous(end);
    start = std::max(end, start + 1);
  }
  for (unsigned i = 6; i < length; i += 6) {
    result += lookups.Position(i).RawValue();
  }
  return result;
}

struct TableLookups {
  LayoutUnit Position(unsigned i) const { return data.positions[i]; }
  unsigned Offset(LayoutUnit x) const { return data.OffsetForPosition(x); }
  unsigned Previous(unsigned i) const { return data.PreviousSafeToBreakOffset(i); }
  const Table& data;
};

struct CompactLookups {
  LayoutUnit Position(unsigned i) const { return data.index.PositionForOffset(i); }
  unsigned Offset(LayoutUnit x) const { return data.index.OffsetForPosition(x); }
  unsigned Previous(unsigned i) const {
    return data.index.PreviousSafeToBreakOffset(i);
  }
  const Compact& data;
};

void Bench() {
  // Many short rounds, of which the fastest was not interrupted.
  using Clock = std::chrono::steady_clock;
  for (unsigned missing : {0, 2}) {
    for (unsigned length : {80, 500, 5000}) {
      const Run run = RandomRun(length, missing, 5, 0);
      const unsigned repeats = 200'000 / length;
      double best[2][2];
      std::fill_n(best[0], 4, 1e9);
      unsigned sums[2] = {};
      for (int round = 0; round < 60; ++round) {
        auto measure = [&](int kind, auto create, auto lookups) {
          auto start = Clock::now();
          for (unsigned i = 0; i < repeats; ++i) {
            const auto data = create();
            asm volatile("" : : "g"(&data) : "memory");
          }
          const auto created = Clock::now();
          const auto data = create();
          for (unsigned i = 0; i < repeats; ++i) {
            sums[kind] += BreakText(lookups(data), length, 400 * 64);
          }
          const std::chrono::duration<double, std::nano> times[2] = {
              created - start, Clock::now() - created};
          for (int i = 0; i < 2; ++i) {
            best[kind][i] = std::min(best[kind][i], times[i].count() / repeats);
          }
        };
        measure(0, [&] { return Table(run); },
                [](const Table& data) { return TableLookups{data}; });
        measure(1, [&] { return Compact(run); },
                [](const Compact& data) { return CompactLookups{data}; });
      }
      EXPECT(sums[0] == sums[1]);
      printf("%4u characters, %u%% without glyphs, ns: table %.0f + %.0f, "
             "compact %.0f + %.0f\n", length, missing, best[0][0], best[0][1],
             best[1][0], best[1][1]);
    }
  }
}

}  // namespace

int main(int, char** argv) {
  if (!strcmp(argv[1], "bench")) {
    Bench();
    return 0;
  }
  TestLookups();
  TestUnsupported();
  puts("text positions: ok");
}
