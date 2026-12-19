// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/chrome_untrusted_web_ui_configs.h"

void RegisterChromeUntrustedWebUIConfigs() {
  // vimbrowser: every chrome-untrusted:// page Chrome registers here (Reading
  // mode, data sharing, Compose, the NTP's Microsoft sign-in) is embedded in
  // Chrome's browser-window UI or NTP, which vimbrowser does not have.
}
