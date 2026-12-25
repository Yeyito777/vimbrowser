// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/download/database/in_progress/ukm_info.h"

namespace download {

UkmInfo::UkmInfo() = default;

UkmInfo::UkmInfo(const UkmInfo& other) = default;

UkmInfo::UkmInfo(DownloadSource download_source)
    : download_source(download_source) {}

UkmInfo::~UkmInfo() = default;

bool UkmInfo::operator==(const UkmInfo& other) const {
  return download_source == other.download_source;
}

}  // namespace download
