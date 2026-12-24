// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_WTF_TEXT_CHARACTER_VECTORS_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_WTF_TEXT_CHARACTER_VECTORS_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <type_traits>

#include "base/compiler_specific.h"
#include "third_party/blink/renderer/platform/wtf/text/ascii_ctype.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_uchar.h"

// The vector loops of StringImpl, on the compiler's own 16-byte vectors.
// Nearly every Blink file includes this, so it must not need Highway or the
// intrinsics headers, which are several times larger than the rest of
// string_impl.h.

namespace blink::character_vectors {

typedef uint8_t Uint8x16 __attribute__((vector_size(16)));
typedef uint8_t Uint8x8 __attribute__((vector_size(8)));
typedef uint16_t Uint16x8 __attribute__((vector_size(16)));

// Reads one vector from `characters`, widening LChar when Vector holds UChar.
template <typename Vector, typename CharacterType>
UNSAFE_BUFFER_USAGE ALWAYS_INLINE Vector Load(const CharacterType* characters) {
  Vector vector;
  // SAFETY: The caller has a whole vector of characters.
  UNSAFE_BUFFERS({
    if constexpr (sizeof(vector[0]) == sizeof(CharacterType)) {
      memcpy(&vector, characters, sizeof(vector));
    } else {
      Uint8x8 narrow;
      memcpy(&narrow, characters, sizeof(narrow));
      vector = __builtin_convertvector(narrow, Vector);
    }
  });
  return vector;
}

template <typename Vector>
ALWAYS_INLINE Vector ToAsciiLower(Vector vector) {
  return vector | (Vector((vector >= 'A') & (vector <= 'Z')) & 0x20);
}

UNSAFE_BUFFER_USAGE ALWAYS_INLINE void Widen(UChar* destination,
                                             const LChar* source,
                                             size_t length) {
  // SAFETY: Every access is below `length`.
  UNSAFE_BUFFERS({
    size_t i = 0;
    for (; i + 16 <= length; i += 16) {
      const auto narrow = Load<Uint8x16>(source + i);
      const Uint16x8 low = __builtin_convertvector(
          __builtin_shufflevector(narrow, narrow, 0, 1, 2, 3, 4, 5, 6, 7),
          Uint16x8);
      const Uint16x8 high = __builtin_convertvector(
          __builtin_shufflevector(narrow, narrow, 8, 9, 10, 11, 12, 13, 14, 15),
          Uint16x8);
      memcpy(destination + i, &low, sizeof(low));
      memcpy(destination + i + 8, &high, sizeof(high));
    }
    for (; i < length; ++i) {
      destination[i] = source[i];
    }
  });
}

template <typename CharacterTypeA, typename CharacterTypeB>
UNSAFE_BUFFER_USAGE ALWAYS_INLINE bool EqualIgnoringAsciiCase(
    const CharacterTypeA* a,
    const CharacterTypeB* b,
    size_t length) {
  constexpr bool kIs8Bit =
      sizeof(CharacterTypeA) == 1 && sizeof(CharacterTypeB) == 1;
  using Vector = std::conditional_t<kIs8Bit, Uint8x16, Uint16x8>;
  constexpr size_t kLanes = kIs8Bit ? 16 : 8;
  // SAFETY: Every access is below `length`.
  UNSAFE_BUFFERS({
    size_t i = 0;
    for (; i + kLanes <= length; i += kLanes) {
      const auto equal = ToAsciiLower(Load<Vector>(a + i)) ==
                         ToAsciiLower(Load<Vector>(b + i));
      if (!__builtin_reduce_and(equal)) {
        return false;
      }
    }
    for (; i < length; ++i) {
      if (ToASCIILower(a[i]) != ToASCIILower(b[i])) {
        return false;
      }
    }
  });
  return true;
}

}  // namespace blink::character_vectors

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_WTF_TEXT_CHARACTER_VECTORS_H_
