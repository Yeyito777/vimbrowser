// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PDF_PDF_EXTENSION_UTIL_H_
#define CHROME_BROWSER_PDF_PDF_EXTENSION_UTIL_H_

#include <string>
#include <vector>

#include "base/values.h"
#include "pdf/buildflags.h"
#include "ui/base/webui/resource_path.h"

#if !BUILDFLAG(ENABLE_PDF)
#error "PDF must be enabled"
#endif

class GURL;

namespace content {
class RenderFrameHost;
}

namespace pdf_extension_util {

// Gets all strings used by the PDF Viewer.
base::DictValue GetStrings();

// Returns the PDF Viewer resource entries.
std::vector<webui::ResourcePath> GetResources();

}  // namespace pdf_extension_util

#endif  // CHROME_BROWSER_PDF_PDF_EXTENSION_UTIL_H_
