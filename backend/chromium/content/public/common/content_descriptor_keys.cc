// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/public/common/content_descriptor_keys.h"

namespace content {

#if BUILDFLAG(IS_ANDROID)



#else
const char kV8SnapshotDataDescriptor[] = "v8_snapshot_data";

const char kV8ContextSnapshotDataDescriptor[] = "v8_context_snapshot_data";
#endif  // BUILDFLAG(IS_ANDROID)

const char kNetworkContextParentDirsDescriptor[] = "network_parent_dirs_pipe";

}  // namespace content
