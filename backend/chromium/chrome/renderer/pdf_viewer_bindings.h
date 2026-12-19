// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_RENDERER_PDF_VIEWER_BINDINGS_H_
#define CHROME_RENDERER_PDF_VIEWER_BINDINGS_H_

namespace content {
class RenderFrame;
}

namespace pdf {

void RegisterViewerScheme();
void MaybeInstallViewerBindings(content::RenderFrame* frame);

}  // namespace pdf
#endif  // CHROME_RENDERER_PDF_VIEWER_BINDINGS_H_
