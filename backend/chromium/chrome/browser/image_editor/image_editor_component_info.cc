// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/image_editor/image_editor_component_info.h"

#include "base/files/file_path.h"
#include "base/memory/singleton.h"

namespace image_editor {

ImageEditorComponentInfo::ImageEditorComponentInfo() = default;

ImageEditorComponentInfo* ImageEditorComponentInfo::GetInstance() {
  return base::Singleton<ImageEditorComponentInfo>::get();
}

base::FilePath ImageEditorComponentInfo::GetInstalledPath() const {
  return installed_path_;
}

}  // namespace image_editor
