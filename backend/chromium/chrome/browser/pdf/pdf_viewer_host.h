// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PDF_PDF_VIEWER_HOST_H_
#define CHROME_BROWSER_PDF_PDF_VIEWER_HOST_H_

#include "components/pdf/common/pdf_viewer.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace content {
class RenderFrameHost;
}

namespace pdf {

void BindViewerHost(content::RenderFrameHost* frame,
                    mojo::PendingReceiver<mojom::ViewerHost> receiver);

// For use only during the current synchronous call.
mojom::ViewerClient* GetViewerClient(content::RenderFrameHost* embedder);

}  // namespace pdf

#endif  // CHROME_BROWSER_PDF_PDF_VIEWER_HOST_H_
