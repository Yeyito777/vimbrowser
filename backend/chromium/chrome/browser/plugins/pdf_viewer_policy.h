// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PLUGINS_PDF_VIEWER_POLICY_H_
#define CHROME_BROWSER_PLUGINS_PDF_VIEWER_POLICY_H_

#include <string>

class GURL;
namespace content {
class BrowserContext;
}

namespace pdf {

// The browser rechecks policy before claiming a stream. The preference sent
// to Blink only controls MIME exposure and classification of embeds.
bool ShouldHandlePdf(content::BrowserContext* context);

// Used for navigation and download classification after attachment checks.
bool CanHandleResponse(content::BrowserContext* context,
                       const GURL& url,
                       const std::string& mime_type);

}  // namespace pdf

#endif  // CHROME_BROWSER_PLUGINS_PDF_VIEWER_POLICY_H_
