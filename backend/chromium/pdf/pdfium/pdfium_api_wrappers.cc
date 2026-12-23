// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "pdf/pdfium/pdfium_api_wrappers.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "pdf/pdf_rect.h"
#include "pdf/pdfium/pdfium_api_string_buffer_adapter.h"
#include "third_party/pdfium/public/cpp/fpdf_scopers.h"
#include "third_party/pdfium/public/fpdf_edit.h"
#include "third_party/pdfium/public/fpdfview.h"

namespace chrome_pdf {

namespace {

// Check that PdfRect and FS_RECTF have the same size and member variables have
// the same offsets, to allow for safe casting between them.
static_assert(sizeof(PdfRect) == sizeof(FS_RECTF));
static_assert(PdfRect::offsetof_left() == offsetof(FS_RECTF, left));
static_assert(PdfRect::offsetof_bottom() == offsetof(FS_RECTF, bottom));
static_assert(PdfRect::offsetof_right() == offsetof(FS_RECTF, right));
static_assert(PdfRect::offsetof_top() == offsetof(FS_RECTF, top));

}  // namespace

const FS_RECTF& FsRectFFromPdfRect(const PdfRect& rect) {
  return reinterpret_cast<const FS_RECTF&>(rect);
}

FS_RECTF& FsRectFFromPdfRect(PdfRect& rect) {
  return reinterpret_cast<FS_RECTF&>(rect);
}

ScopedFPDFDocument LoadPdfData(base::span<const uint8_t> pdf_data) {
  return LoadPdfDataWithPassword(pdf_data, std::string());
}

ScopedFPDFDocument LoadPdfDataWithPassword(base::span<const uint8_t> pdf_data,
                                           const std::string& password) {
  return ScopedFPDFDocument(FPDF_LoadMemDocument64(
      pdf_data.data(), pdf_data.size(), password.c_str()));
}

std::optional<PdfRect> GetAnnotRect(FPDF_ANNOTATION annot) {
  PdfRect rect;
  if (!FPDFAnnot_GetRect(annot, &FsRectFFromPdfRect(rect))) {
    return std::nullopt;
  }
  return rect;
}

std::optional<PdfRect> GetPageBoundingBox(FPDF_PAGE page) {
  PdfRect rect;
  if (!FPDF_GetPageBoundingBox(page, &FsRectFFromPdfRect(rect))) {
    return std::nullopt;
  }
  return rect;
}

std::optional<PdfRect> GetPageObjectBounds(FPDF_PAGEOBJECT page_object) {
  PdfRect rect;
  if (!FPDFPageObj_GetBounds(page_object, rect.writable_left(),
                             rect.writable_bottom(), rect.writable_right(),
                             rect.writable_top())) {
    return std::nullopt;
  }
  return rect;
}

std::u16string GetPageObjectMarkName(FPDF_PAGEOBJECTMARK mark) {
  // FPDFPageObjMark_GetName() naturally handles null `mark` inputs, so no
  // explicit check.

  std::u16string name;
  // NOLINT used below because this is required by the PDFium API interaction.
  unsigned long buflen_bytes = 0;  // NOLINT(runtime/int)
  if (!FPDFPageObjMark_GetName(mark, nullptr, 0, &buflen_bytes)) {
    return name;
  }

  // PDFium should never return an odd number of bytes for 16-bit chars.
  static_assert(sizeof(FPDF_WCHAR) == sizeof(char16_t));
  CHECK_EQ(buflen_bytes % 2, 0u);

  // Number of characters, including the NUL.
  const size_t expected_size = base::checked_cast<size_t>(buflen_bytes / 2);
  PDFiumAPIStringBufferAdapter adapter(&name, expected_size,
                                       /*check_expected_size=*/true);
  unsigned long actual_buflen_bytes = 0;  // NOLINT(runtime/int)
  bool result =
      FPDFPageObjMark_GetName(mark, static_cast<FPDF_WCHAR*>(adapter.GetData()),
                              buflen_bytes, &actual_buflen_bytes);
  CHECK(result);

  // Reuse `expected_size`, as `actual_buflen_bytes` divided by 2 is equal.
  CHECK_EQ(actual_buflen_bytes, buflen_bytes);
  adapter.Close(expected_size);
  return name;
}

std::optional<PdfRect> GetTextCharBox(FPDF_TEXTPAGE text_page, int index) {
  double left;
  double right;
  double bottom;
  double top;
  if (!FPDFText_GetCharBox(text_page, index, &left, &right, &bottom, &top)) {
    return std::nullopt;
  }
  return PdfRect(/*left=*/left,
                 /*bottom=*/bottom,
                 /*right=*/right,
                 /*top=*/top);
}

}  // namespace chrome_pdf
