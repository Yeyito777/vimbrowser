// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_HTML_PARSER_PLAIN_RUN_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_HTML_PARSER_PLAIN_RUN_H_

#include <algorithm>
#include <array>
#include <type_traits>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "third_party/blink/renderer/core/html/parser/literal_buffer.h"

#if defined(BLINK_ENABLE_VECTORIZED_HTML_SCANNING)
#include "third_party/highway/src/hwy/highway.h"
#endif

namespace blink {

// Appends the characters at the start of `in` to `out`, up to the first that
// is `kStop1`, `kStop2` or not above '\r' (NUL and the line breaks need the
// tokenizer; the other control characters only end the run early). Returns how
// many there were.
template <LChar kStop1, LChar kStop2, typename CharT, wtf_size_t kInlineSize>
#if defined(BLINK_ENABLE_VECTORIZED_HTML_SCANNING)
HWY_ATTR
#endif
    size_t AppendPlainRun(base::span<const CharT> in,
                          UCharLiteralBuffer<kInlineSize>& out) {
  static_assert(kStop1 > '\r' && kStop2 > '\r');
  const size_t size = in.size();
  size_t pos = 0;

#if defined(BLINK_ENABLE_VECTORIZED_HTML_SCANNING)
  namespace hw = hwy::HWY_NAMESPACE;
  using Lane = std::conditional_t<sizeof(CharT) == 1, uint8_t, uint16_t>;
  constexpr size_t kLanes = 16 / sizeof(CharT);
  const hw::FixedTag<Lane, kLanes> tag;
  const auto stop1 = hw::Set(tag, Lane{kStop1});
  const auto stop2 = hw::Set(tag, Lane{kStop2});
  const auto last_control = hw::Set(tag, Lane{'\r'});
  while (size - pos >= kLanes) {
    std::array<CharT, kLanes> block;
    // SAFETY: the loop condition leaves at least `kLanes` characters.
    UNSAFE_BUFFERS(std::copy_n(in.data() + pos, kLanes, block.data()));
    const auto chars =
        hw::LoadU(tag, reinterpret_cast<const Lane*>(block.data()));
    const auto stops = hw::Or(hw::Or(hw::Eq(chars, stop1), hw::Eq(chars, stop2)),
                              hw::Eq(hw::Min(chars, last_control), chars));
    const intptr_t first = hw::FindFirstTrue(tag, stops);
    if (first >= 0) {
      out.AddBlock(block, static_cast<wtf_size_t>(first));
      return pos + static_cast<size_t>(first);
    }
    out.AddBlock(block, kLanes);
    pos += kLanes;
  }
#endif

  for (; pos < size; ++pos) {
    // SAFETY: `pos` is below `size`.
    const CharT c = UNSAFE_BUFFERS(in.data()[pos]);
    if (c == kStop1 || c == kStop2 || c <= '\r') {
      break;
    }
    out.AddChar(c);
  }
  return pos;
}

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_HTML_PARSER_PLAIN_RUN_H_
