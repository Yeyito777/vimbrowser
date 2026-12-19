// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/pdf/common/pdf_util.h"

#include <algorithm>

#include "base/metrics/histogram_macros.h"
#include "base/no_destructor.h"
#include "components/pdf/common/constants.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace {

// LINT.IfChange(PdfBackgroundColor)
constexpr SkColor kPdfExtensionBackgroundColor = SkColorSetRGB(40, 40, 40);
// clang-format off
// LINT.ThenChange(//chrome/browser/resources/pdf/pdf_embedder.css:PdfBackgroundColor, //chrome/browser/resources/pdf/pdf_viewer.ts:PdfBackgroundColor)
// clang-format on

}  // namespace

void ReportPDFLoadStatus(PDFLoadStatus status) {
  UMA_HISTOGRAM_ENUMERATION("PDF.LoadStatus2", status,
                            PDFLoadStatus::kPdfLoadStatusCount);
}

bool IsPdfExtensionOrigin(const url::Origin& origin) {
  static const base::NoDestructor<url::Origin> viewer(
      url::Origin::Create(GURL(pdf::kViewerUrl)));
  return origin == *viewer;
}

bool IsPdfInternalPluginAllowedOrigin(
    const url::Origin& origin,
    base::span<const url::Origin> additional_allowed_origins) {
  // Only allow the PDF plugin in the known, trustworthy origins that are
  // allowlisted. See also https://crbug.com/520422 and
  // https://crbug.com/1027173.
  return IsPdfExtensionOrigin(origin) ||
         std::ranges::contains(additional_allowed_origins, origin);
}

SkColor GetPdfBackgroundColor() {
  return kPdfExtensionBackgroundColor;
}
