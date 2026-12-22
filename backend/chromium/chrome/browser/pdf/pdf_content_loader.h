// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PDF_PDF_CONTENT_LOADER_H_
#define CHROME_BROWSER_PDF_PDF_CONTENT_LOADER_H_

#include <memory>
#include <optional>

#include "content/public/browser/frame_tree_node_id.h"
#include "url/gurl.h"

namespace content {
class NavigationHandle;
class URLLoaderRequestInterceptor;
}  // namespace content

namespace pdf {

// Reserve the viewer's stream for this PDF child and return its original URL.
std::optional<GURL> ClaimPdfContent(content::NavigationHandle& handle);

// For browser-initiated PDF content navigations only. An invalid or consumed
// reservation must not fall through to the network.
std::unique_ptr<content::URLLoaderRequestInterceptor>
CreatePdfContentInterceptor(content::FrameTreeNodeId node);

}  // namespace pdf

#endif  // CHROME_BROWSER_PDF_PDF_CONTENT_LOADER_H_
