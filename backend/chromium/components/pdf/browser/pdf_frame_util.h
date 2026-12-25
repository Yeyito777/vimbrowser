// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PDF_BROWSER_PDF_FRAME_UTIL_H_
#define COMPONENTS_PDF_BROWSER_PDF_FRAME_UTIL_H_

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace pdf_frame_util {

// For OOPIF PDF viewer only. Gets the embedder `RenderFrameHost` given the PDF
// content host. Returns nullptr if `content_host` is an invalid PDF content
// host.
content::RenderFrameHost* GetEmbedderHost(
    content::RenderFrameHost* content_host);

}  // namespace pdf_frame_util

#endif  // COMPONENTS_PDF_BROWSER_PDF_FRAME_UTIL_H_
