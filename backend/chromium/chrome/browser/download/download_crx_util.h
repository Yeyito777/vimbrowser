// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Download code which handles CRX files (extensions, themes, apps, ...).

#ifndef CHROME_BROWSER_DOWNLOAD_DOWNLOAD_CRX_UTIL_H_
#define CHROME_BROWSER_DOWNLOAD_DOWNLOAD_CRX_UTIL_H_

class Profile;

namespace download {
class DownloadItem;
}

namespace download_crx_util {

// vimbrowser: always false; extensions are never installed from downloads.
bool IsExtensionDownload(const download::DownloadItem& download_item);
bool IsTrustedExtensionDownload(Profile* profile,
                                const download::DownloadItem& item);

}  // namespace download_crx_util

#endif  // CHROME_BROWSER_DOWNLOAD_DOWNLOAD_CRX_UTIL_H_
