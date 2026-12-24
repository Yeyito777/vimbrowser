// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: built with enterprise_data_controls=false. Chrome still calls
// these clipboard / find-bar policy hooks; with no data-controls policy they
// allow everything, exactly like the real implementation does when no rule
// applies.

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "chrome/browser/enterprise/data_protection/data_protection_clipboard_utils.h"

namespace enterprise_data_protection {

void IsClipboardCopyAllowedByPolicy(
    const content::ClipboardEndpoint& source,
    const ui::ClipboardMetadata& metadata,
    const content::ClipboardPasteData& data,
    content::ContentBrowserClient::IsClipboardCopyAllowedCallback callback) {
  std::move(callback).Run(metadata.format_type, data, std::nullopt);
}

bool IsDragAllowedByPolicy(const content::ClipboardEndpoint& source,
                           const content::DropData& drop_data) {
  return true;
}

}  // namespace enterprise_data_protection
