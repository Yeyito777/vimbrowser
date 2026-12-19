// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PDF_PDF_VIEWER_LOADER_H_
#define CHROME_BROWSER_PDF_PDF_VIEWER_LOADER_H_

#include "content/public/browser/frame_tree_node_id.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "services/network/public/mojom/url_loader_factory.mojom-forward.h"

namespace content {
class RenderFrameHost;
}

namespace pdf {

// Only serves index.html for the pending child of a claimed PDF stream.
mojo::PendingRemote<network::mojom::URLLoaderFactory>
CreateViewerNavigationFactory(content::FrameTreeNodeId node);

// Returns an empty remote outside a registered PDF viewer frame.
mojo::PendingRemote<network::mojom::URLLoaderFactory>
CreateViewerResourceFactory(content::RenderFrameHost* frame);

}  // namespace pdf
#endif  // CHROME_BROWSER_PDF_PDF_VIEWER_LOADER_H_
