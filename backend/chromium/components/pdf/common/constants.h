// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PDF_COMMON_CONSTANTS_H_
#define COMPONENTS_PDF_COMMON_CONSTANTS_H_

namespace pdf {

// Only the isolated viewer UI process receives the viewer bindings.
inline constexpr char kViewerProcess[] = "pdf-viewer-process";
inline constexpr char kViewerScheme[] = "chrome-extension";

// Stable origin shared with the shell's native PDF hint integration.
inline constexpr char kViewerUrl[] =
    "chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai/index.html";

inline constexpr char kViewerCsp[] =
    "script-src 'self' chrome://resources; object-src * blob: externalfile: "
    "file: filesystem: data:; base-uri 'none'; worker-src 'none'";

// MIME type of the internal PDF plugin.
inline constexpr char kInternalPluginMimeType[] =
    "application/x-google-chrome-pdf";

// MIME type of PDFs.
inline constexpr char kPDFMimeType[] = "application/pdf";

}  // namespace pdf

#endif  // COMPONENTS_PDF_COMMON_CONSTANTS_H_
