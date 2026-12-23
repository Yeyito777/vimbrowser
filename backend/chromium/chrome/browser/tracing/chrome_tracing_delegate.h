// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_TRACING_CHROME_TRACING_DELEGATE_H_
#define CHROME_BROWSER_TRACING_CHROME_TRACING_DELEGATE_H_

#include <optional>

#include "base/no_destructor.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "content/public/browser/tracing_delegate.h"


namespace tracing {
class BackgroundTracingStateManager;
}

class ChromeTracingDelegate : public content::TracingDelegate {
 public:
  // Whether system-wide performance trace collection using the external system
  // tracing service is enabled.
  static bool IsSystemWideTracingEnabled();

  ChromeTracingDelegate();
  ~ChromeTracingDelegate() override;

  // content::TracingDelegate implementation:
  bool IsRecordingAllowed(bool requires_anonymized_data,
                          base::TimeTicks session_start) const override;
  bool ShouldSaveUnuploadedTrace() const override;
  std::unique_ptr<tracing::BackgroundTracingStateManager> CreateStateManager()
      override;

};

#endif  // CHROME_BROWSER_TRACING_CHROME_TRACING_DELEGATE_H_
