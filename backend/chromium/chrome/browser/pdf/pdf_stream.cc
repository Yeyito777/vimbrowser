// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/pdf/pdf_stream.h"

#include <utility>

#include "net/http/http_response_headers.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

namespace pdf {

PdfStream::PdfStream(bool embedded,
                     blink::mojom::TransferrableURLLoaderPtr loader,
                     const GURL& original_url)
    : embedded_(embedded),
      original_url_(original_url),
      stream_url_(loader->url),
      loader_(std::move(loader)) {
  if (auto& headers = loader_->head->headers) {
    coep_header_ = headers->GetNormalizedHeader("Cross-Origin-Embedder-Policy")
                       .value_or("");
  }
}

PdfStream::~PdfStream() = default;

blink::mojom::TransferrableURLLoaderPtr
PdfStream::TakeTransferrableURLLoader() {
  return std::move(loader_);
}

}  // namespace pdf
