// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_DOWNLOAD_DATABASE_IN_PROGRESS_UKM_INFO_H_
#define COMPONENTS_DOWNLOAD_DATABASE_IN_PROGRESS_UKM_INFO_H_

#include <stdint.h>

#include "components/download/public/common/download_source.h"

namespace download {

// Contains what is known about where a download came from.
struct UkmInfo {
 public:
  UkmInfo();
  explicit UkmInfo(DownloadSource download_source);
  UkmInfo(const UkmInfo& other);
  ~UkmInfo();

  bool operator==(const UkmInfo& other) const;

  // The source that triggered the download.
  DownloadSource download_source = DownloadSource::UNKNOWN;
};

}  // namespace download

#endif  // COMPONENTS_DOWNLOAD_DATABASE_IN_PROGRESS_UKM_INFO_H_
