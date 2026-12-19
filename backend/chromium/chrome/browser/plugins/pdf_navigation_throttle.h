// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PLUGINS_PDF_NAVIGATION_THROTTLE_H_
#define CHROME_BROWSER_PLUGINS_PDF_NAVIGATION_THROTTLE_H_

#include "content/public/browser/navigation_throttle.h"

namespace content {
class NavigationThrottleRegistry;
}  // namespace content

namespace pdf {

class PdfNavigationThrottle final : public content::NavigationThrottle {
 public:
  explicit PdfNavigationThrottle(content::NavigationThrottleRegistry& registry);
  PdfNavigationThrottle(const PdfNavigationThrottle&) = delete;
  PdfNavigationThrottle& operator=(const PdfNavigationThrottle&) = delete;
  ~PdfNavigationThrottle() override;

  // `content::NavigationThrottle`:
  const char* GetNameForLogging() override;
  ThrottleCheckResult WillProcessResponse() override;
  ThrottleCheckResult WillStartRequest() override;

 private:
  void LoadPlaceholderHTML();
};

}  // namespace pdf

#endif  // CHROME_BROWSER_PLUGINS_PDF_NAVIGATION_THROTTLE_H_
