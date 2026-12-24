// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gfx/codec/webp_codec.h"

#include <vector>

#include "ui/gfx/codec/vector_wstream.h"

namespace gfx {

// Encoder ---------------------------------------------------------------------

namespace {

std::optional<std::vector<uint8_t>> PixmapEncode(const SkPixmap& input,
                                                 int quality) {
  std::vector<uint8_t> output;
  VectorWStream dst(&output);

  SkWebpEncoder::Options options;
  options.fQuality = quality;
  bool use_lossless_webp = quality >= 100;
  options.fCompression = use_lossless_webp
                             ? SkWebpEncoder::Compression::kLossless
                             : SkWebpEncoder::Compression::kLossy;

  if (!SkWebpEncoder::Encode(&dst, input, options)) {
    return std::nullopt;
  }

  return output;
}

}  // namespace

std::optional<std::vector<uint8_t>> WebpCodec::Encode(const SkBitmap& src,
                                                      int quality) {
  SkPixmap pixmap;
  if (!src.peekPixels(&pixmap)) {
    return std::nullopt;
  }

  return PixmapEncode(pixmap, quality);
}

}  // namespace gfx
