// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Download code which handles CRX files (extensions, themes, apps, ...).

#include "chrome/browser/download/download_crx_util.h"

#include "components/download/public/common/download_item.h"
#include "extensions/buildflags/buildflags.h"

static_assert(BUILDFLAG(ENABLE_EXTENSIONS_CORE));

namespace download_crx_util {

// vimbrowser: extensions are never installed, so a downloaded CRX or user
// script is an ordinary file download.
bool IsExtensionDownload(const download::DownloadItem& download_item) {
  return false;
}

bool IsTrustedExtensionDownload(Profile* profile,
                                const download::DownloadItem& item) {
  return false;
}

}  // namespace download_crx_util
