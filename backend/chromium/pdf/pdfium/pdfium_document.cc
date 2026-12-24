// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "pdf/pdfium/pdfium_document.h"

#include "pdf/pdfium/pdfium_api_wrappers.h"
#include "third_party/pdfium/public/fpdf_dataavail.h"

namespace chrome_pdf {

PDFiumDocument::PDFiumDocument(base::span<const uint8_t> data) : data_(data) {}

PDFiumDocument::~PDFiumDocument() = default;

void PDFiumDocument::LoadDocument(const std::string& password) {
  doc_handle_ = LoadPdfDataWithPassword(data_, password);
}

void PDFiumDocument::InitializeForm(FPDF_FORMFILLINFO* form_info) {
  form_handle_.reset(FPDFDOC_InitFormFillEnvironment(doc(), form_info));
}

bool PDFiumDocument::IsLinearized() const {
  return FPDF_IsLinearized(data_.data(), data_.size());
}

}  // namespace chrome_pdf
