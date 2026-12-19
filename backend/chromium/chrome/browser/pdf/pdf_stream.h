// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PDF_PDF_STREAM_H_
#define CHROME_BROWSER_PDF_PDF_STREAM_H_

#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "components/pdf/common/constants.h"
#include "third_party/blink/public/mojom/loader/transferrable_url_loader.mojom.h"
#include "url/gurl.h"

namespace pdf {

// A response intercepted before commit, owned by its PDF embedder document.
// Only the PDF content frame can consume its loader, exactly once.
class PdfStream {
 public:
  PdfStream(bool embedded,
            blink::mojom::TransferrableURLLoaderPtr loader,
            const GURL& original_url);
  ~PdfStream();

  base::WeakPtr<PdfStream> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }
  blink::mojom::TransferrableURLLoaderPtr TakeTransferrableURLLoader();

  bool embedded() const { return embedded_; }
  const GURL& original_url() const { return original_url_; }
  const GURL& stream_url() const { return stream_url_; }
  const std::string& coep_header() const { return coep_header_; }
  GURL handler_url() const { return GURL(kViewerUrl); }

  // Unset until the verified viewer document has initialized.
  std::optional<bool> allow_javascript() const { return allow_javascript_; }
  void set_allow_javascript(bool allow) { allow_javascript_ = allow; }

 private:
  const bool embedded_;
  const GURL original_url_;
  const GURL stream_url_;
  std::string coep_header_;
  std::optional<bool> allow_javascript_;
  blink::mojom::TransferrableURLLoaderPtr loader_;
  base::WeakPtrFactory<PdfStream> weak_factory_{this};
};

}  // namespace pdf

#endif  // CHROME_BROWSER_PDF_PDF_STREAM_H_
