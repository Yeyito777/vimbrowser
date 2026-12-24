// Compares character_vectors.h with the Highway loops it replaced and with a
// loop over single characters. See test-engine-character-vectors.py.
#include <hwy/highway.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

#define ALWAYS_INLINE inline __attribute__((always_inline))
#define UNSAFE_BUFFER_USAGE
#define UNSAFE_BUFFERS(...) __VA_ARGS__
#define NOINLINE __attribute__((noinline))

namespace blink {
using LChar = unsigned char;
using UChar = char16_t;
template <typename T>
ALWAYS_INLINE T ToASCIILower(T c) {
  return c | ((c >= 'A' && c <= 'Z') << 5);
}
}  // namespace blink

#include "character_vectors.h"

using blink::LChar;
using blink::UChar;
namespace hw = hwy::HWY_NAMESPACE;

// The loops that string_impl.h had.
namespace highway {

ALWAYS_INLINE void Widen(UChar* dst, const LChar* src, size_t length) {
  constexpr hw::FixedTag<uint16_t, 8> d16;
  constexpr hw::FixedTag<uint8_t, 16> d8;
  size_t i = 0;
  for (; i + 16 <= length; i += 16) {
    const auto v8 = hw::LoadU(d8, src + i);
    hw::StoreU(hw::PromoteLowerTo(d16, v8), d16,
               reinterpret_cast<uint16_t*>(dst + i));
    hw::StoreU(hw::PromoteUpperTo(d16, v8), d16,
               reinterpret_cast<uint16_t*>(dst + i + 8));
  }
  for (; i < length; ++i) {
    dst[i] = src[i];
  }
}

template <typename D, typename V>
ALWAYS_INLINE V Lower(D d, V v) {
  auto upper = hw::And(hw::Ge(v, hw::Set(d, 'A')), hw::Le(v, hw::Set(d, 'Z')));
  return hw::IfThenElse(upper, hw::Or(v, hw::Set(d, 0x20)), v);
}

template <typename A, typename B>
ALWAYS_INLINE bool Equal(const A* a, const B* b, size_t length) {
  constexpr bool k8 = sizeof(A) == 1 && sizeof(B) == 1;
  constexpr size_t kLanes = k8 ? 16 : 8;
  constexpr hw::FixedTag<std::conditional_t<k8, uint8_t, uint16_t>, kLanes> d;
  auto load = [&](const auto* p) __attribute__((always_inline)) {
    if constexpr (k8) {
      return hw::LoadU(d, p);
    } else if constexpr (sizeof(*p) == 1) {
      return hw::PromoteTo(d, hw::LoadU(hw::FixedTag<uint8_t, 8>(), p));
    } else {
      return hw::LoadU(d, reinterpret_cast<const uint16_t*>(p));
    }
  };
  size_t i = 0;
  for (; i + kLanes <= length; i += kLanes) {
    if (!hw::AllTrue(d, hw::Eq(Lower(d, load(a + i)), Lower(d, load(b + i))))) {
      return false;
    }
  }
  for (; i < length; ++i) {
    if (blink::ToASCIILower(a[i]) != blink::ToASCIILower(b[i])) {
      return false;
    }
  }
  return true;
}

}  // namespace highway

namespace {

#define CHECK(condition)                                        \
  do {                                                          \
    if (!(condition)) {                                         \
      std::printf("line %d: %s\n", __LINE__, #condition);       \
      std::exit(1);                                             \
    }                                                           \
  } while (0)

// Exact heap blocks, so that AddressSanitizer sees any access past the end.
template <typename T>
std::unique_ptr<T[]> Block(size_t length) {
  return std::unique_ptr<T[]>(new T[length]);
}

template <typename A, typename B>
void CheckEqual(const A* a, const B* b, size_t length) {
  bool expected = true;
  for (size_t i = 0; i < length; ++i) {
    expected &= blink::ToASCIILower(a[i]) == blink::ToASCIILower(b[i]);
  }
  CHECK(blink::character_vectors::EqualIgnoringAsciiCase(a, b, length) ==
        expected);
  CHECK(highway::Equal(a, b, length) == expected);
}

template <typename A, typename B>
void TestEqual() {
  constexpr unsigned kA = sizeof(A) == 1 ? 0x100 : 0x10000;
  constexpr unsigned kB = sizeof(B) == 1 ? 0x100 : 0x10000;
  // Every character, in every lane and in the tail, next to its other case,
  // its neighbours and the same low byte with another high byte.
  for (size_t length : {size_t{1}, size_t{16}, size_t{19}}) {
    auto a = Block<A>(length);
    auto b = Block<B>(length);
    for (unsigned c = 0; c < kA; ++c) {
      for (unsigned other : {c, c ^ 0x20, c + 1, c - 1, c ^ 0x80, c ^ 0x100,
                             c ^ 0x8000, c & 0xff}) {
        if (other >= kB) {
          continue;
        }
        for (size_t i = 0; i < length; ++i) {
          a[i] = 'k';
          b[i] = 'K';
        }
        const size_t at = c % length;
        a[at] = static_cast<A>(c);
        b[at] = static_cast<B>(other);
        CheckEqual(a.get(), b.get(), length);
      }
    }
  }
  // Every length up to 70, with one difference in every place.
  std::mt19937 random(1);
  for (size_t length = 0; length <= 70; ++length) {
    auto a = Block<A>(length);
    auto b = Block<B>(length);
    for (size_t i = 0; i < length; ++i) {
      a[i] = static_cast<A>(random() % 128);
      b[i] = static_cast<B>(
          random() % 2 ? blink::ToASCIILower(a[i]) : a[i]);
    }
    CheckEqual(a.get(), b.get(), length);
    for (size_t i = 0; i < length; ++i) {
      const B saved = b[i];
      b[i] = static_cast<B>(b[i] ^ 0x10);
      CheckEqual(a.get(), b.get(), length);
      b[i] = saved;
    }
  }
}

void TestWiden() {
  std::mt19937 random(2);
  for (size_t length = 0; length <= 300; ++length) {
    auto source = Block<LChar>(length);
    auto destination = Block<UChar>(length);
    for (size_t i = 0; i < length; ++i) {
      source[i] = static_cast<LChar>(length < 256 ? random() : i);
    }
    blink::character_vectors::Widen(destination.get(), source.get(), length);
    for (size_t i = 0; i < length; ++i) {
      CHECK(destination[i] == source[i]);
    }
  }
}

template <typename Function>
double Nanoseconds(size_t length, Function function) {
  const size_t rounds = 2'000'000 / (length / 16 + 2);
  double best = 1e9;
  for (int attempt = 0; attempt < 15; ++attempt) {
    const auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < rounds; ++i) {
      function();
    }
    const std::chrono::duration<double, std::nano> time =
        std::chrono::steady_clock::now() - start;
    best = std::min(best, time.count() / rounds);
  }
  return best;
}

template <typename T>
ALWAYS_INLINE void Use(T value) {
  asm volatile("" : : "r"(value) : "memory");
}

// The length must not be a constant where the loops are inlined.
ALWAYS_INLINE size_t Hide(size_t value) {
  asm volatile("" : "+r"(value));
  return value;
}

template <typename A, typename B>
void BenchEqual(const char* name) {
  for (size_t length : {4, 7, 8, 15, 16, 24, 64, 1000}) {
    std::vector<A> a(length, 'k');
    std::vector<B> b(length, 'K');
    const double before = Nanoseconds(length, [&] {
      Use(highway::Equal(a.data(), b.data(), Hide(length)));
    });
    const double after = Nanoseconds(length, [&] {
      Use(blink::character_vectors::EqualIgnoringAsciiCase(a.data(), b.data(),
                                                            Hide(length)));
    });
    std::printf("%-12s %5zu  %8.2f ns  %8.2f ns\n", name, length, before,
                after);
  }
}

void Bench() {
  std::printf("%-12s %5s  %11s  %11s\n", "", "chars", "Highway", "vectors");
  BenchEqual<LChar, LChar>("equal 8/8");
  BenchEqual<UChar, LChar>("equal 16/8");
  BenchEqual<UChar, UChar>("equal 16/16");
  for (size_t length : {4, 8, 15, 16, 24, 64, 1000}) {
    std::vector<LChar> source(length, 'k');
    std::vector<UChar> destination(length);
    const double before = Nanoseconds(length, [&] {
      highway::Widen(destination.data(), source.data(), Hide(length));
      Use(destination.data());
    });
    const double after = Nanoseconds(length, [&] {
      blink::character_vectors::Widen(destination.data(), source.data(),
                                      Hide(length));
      Use(destination.data());
    });
    std::printf("%-12s %5zu  %8.2f ns  %8.2f ns\n", "widen", length, before,
                after);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && !std::strcmp(argv[1], "bench")) {
    Bench();
    return 0;
  }
  TestEqual<LChar, LChar>();
  TestEqual<UChar, LChar>();
  TestEqual<UChar, UChar>();
  TestWiden();
  std::puts("Character vectors agree with Highway and with single characters.");
}
