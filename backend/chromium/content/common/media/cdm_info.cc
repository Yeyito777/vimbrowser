// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/public/common/cdm_info.h"

#include "base/check.h"
#include "media/cdm/cdm_type.h"

namespace content {

CdmInfo::CdmInfo(const std::string& key_system,
                 media::CdmCapability capability,
                 const std::string& name,
                 const media::CdmType& type,
                 const base::FilePath& path)
    : key_system(key_system),
      capability(std::move(capability)),
      name(name),
      type(type),
      path(path) {
  DCHECK(!this->capability.encryption_schemes.empty());
}

CdmInfo::CdmInfo(const CdmInfo& other) = default;

CdmInfo::~CdmInfo() = default;

}  // namespace content
