// Copyright 2014 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#include "public/fpdf_dataavail.h"

#include <stdint.h>

#include <optional>

#include "core/fpdfapi/parser/cpdf_linearized_header.h"
#include "core/fpdfapi/parser/cpdf_syntax_parser.h"
#include "core/fpdfapi/parser/fpdf_parser_utility.h"
#include "core/fxcrt/cfx_read_only_span_stream.h"
#include "core/fxcrt/compiler_specific.h"
#include "core/fxcrt/retain_ptr.h"
#include "core/fxcrt/span.h"

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV FPDF_IsLinearized(const void* data_buf,
                                                      size_t size) {
  // SAFETY: required from caller.
  auto file = pdfium::MakeRetain<CFX_ReadOnlySpanStream>(UNSAFE_BUFFERS(
      pdfium::span(static_cast<const uint8_t*>(data_buf), size)));
  const std::optional<FX_FILESIZE> header_offset = GetHeaderOffset(file);
  if (!header_offset.has_value()) {
    return false;
  }

  CPDF_SyntaxParser parser(std::move(file), header_offset.value());
  return HasLinearizedHeader(&parser);
}
