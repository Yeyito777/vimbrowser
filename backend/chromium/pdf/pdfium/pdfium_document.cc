// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "pdf/pdfium/pdfium_document.h"

#include "base/compiler_specific.h"
#include "base/numerics/safe_conversions.h"
#include "pdf/pdfium/pdfium_api_wrappers.h"
#include "third_party/pdfium/public/fpdf_dataavail.h"

namespace chrome_pdf {

namespace {

int GetBlock(void* param,
             unsigned long position,
             unsigned char* buffer,
             unsigned long size) {
  const auto& data = *static_cast<base::span<const uint8_t>*>(param);
  if (position > data.size() || size > data.size() - position) {
    return 0;
  }
  // SAFETY: Required from caller across PDFium public API.
  UNSAFE_BUFFERS(base::span(buffer, size))
      .copy_from(data.subspan(position, size));
  return 1;
}

FPDF_BOOL IsDataAvailable(FX_FILEAVAIL* avail, size_t offset, size_t size) {
  return true;
}

}  // namespace

PDFiumDocument::PDFiumDocument(base::span<const uint8_t> data) : data_(data) {}

PDFiumDocument::~PDFiumDocument() = default;

void PDFiumDocument::LoadDocument(const std::string& password) {
  doc_handle_ = LoadPdfDataWithPassword(data_, password);
}

void PDFiumDocument::InitializeForm(FPDF_FORMFILLINFO* form_info) {
  form_handle_.reset(FPDFDOC_InitFormFillEnvironment(doc(), form_info));
}

bool PDFiumDocument::IsLinearized() const {
  base::span<const uint8_t> data = data_;
  FPDF_FILEACCESS file_access = {
      .m_FileLen = base::checked_cast<unsigned long>(data.size()),
      .m_GetBlock = &GetBlock,
      .m_Param = &data};
  FX_FILEAVAIL file_avail = {.version = 1, .IsDataAvail = &IsDataAvailable};
  ScopedFPDFAvail avail(FPDFAvail_Create(&file_avail, &file_access));
  return FPDFAvail_IsLinearized(avail.get()) == PDF_LINEARIZED;
}

}  // namespace chrome_pdf
