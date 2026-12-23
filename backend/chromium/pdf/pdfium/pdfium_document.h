// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef PDF_PDFIUM_PDFIUM_DOCUMENT_H_
#define PDF_PDFIUM_PDFIUM_DOCUMENT_H_

#include <stdint.h>

#include <string>

#include "base/containers/span.h"
#include "base/memory/raw_span.h"
#include "third_party/pdfium/public/cpp/fpdf_scopers.h"
#include "third_party/pdfium/public/fpdfview.h"

namespace chrome_pdf {

class PDFiumDocument {
 public:
  // PDFium reads `data` in place, so it must outlive this object.
  explicit PDFiumDocument(base::span<const uint8_t> data);
  PDFiumDocument(const PDFiumDocument&) = delete;
  PDFiumDocument& operator=(const PDFiumDocument&) = delete;
  ~PDFiumDocument();

  FPDF_DOCUMENT doc() const { return doc_handle_.get(); }
  FPDF_FORMHANDLE form() const { return form_handle_.get(); }

  void LoadDocument(const std::string& password);
  void InitializeForm(FPDF_FORMFILLINFO* form_info);

  // Whether the file was optimized for partial loading.
  bool IsLinearized() const;

 private:
  const base::raw_span<const uint8_t> data_;

  // The PDFium wrapper object for the document.
  ScopedFPDFDocument doc_handle_;

  // The PDFium wrapper for form data.  Used even if there are no form controls
  // on the page. Must come after `doc_handle_` to prevent outliving it.
  ScopedFPDFFormHandle form_handle_;
};

}  // namespace chrome_pdf

#endif  // PDF_PDFIUM_PDFIUM_DOCUMENT_H_
