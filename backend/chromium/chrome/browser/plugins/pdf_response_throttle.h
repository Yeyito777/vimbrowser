// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PLUGINS_PDF_RESPONSE_THROTTLE_H_
#define CHROME_BROWSER_PLUGINS_PDF_RESPONSE_THROTTLE_H_

#include "content/public/browser/frame_tree_node_id.h"
#include "third_party/blink/public/common/loader/url_loader_throttle.h"

// Converts an inline application/pdf response to an isolated viewer embedder
// and transfers the original loader to the PDF stream manager.
class PdfResponseThrottle final : public blink::URLLoaderThrottle {
 public:
  PdfResponseThrottle(bool embedded, content::FrameTreeNodeId frame_tree_node_id);
  PdfResponseThrottle(const PdfResponseThrottle&) = delete;
  PdfResponseThrottle& operator=(const PdfResponseThrottle&) = delete;
  ~PdfResponseThrottle() override;

 private:
  void WillProcessResponse(const GURL& response_url,
                           network::mojom::URLResponseHead* response_head,
                           bool* defer) override;

  const bool embedded_;
  const content::FrameTreeNodeId frame_tree_node_id_;
};

#endif  // CHROME_BROWSER_PLUGINS_PDF_RESPONSE_THROTTLE_H_
