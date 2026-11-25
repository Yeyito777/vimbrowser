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
#include "base/no_destructor.h"
#include "chrome/browser/enterprise/data_protection/data_protection_clipboard_utils.h"
#include "components/enterprise/data_controls/content/browser/last_replaced_clipboard_data.h"

namespace enterprise_data_protection {

void PasteIfAllowedByPolicy(
    const content::ClipboardEndpoint& source,
    const content::ClipboardEndpoint& destination,
    const ui::ClipboardMetadata& metadata,
    content::ClipboardPasteData clipboard_paste_data,
    content::ContentBrowserClient::IsClipboardPasteAllowedCallback callback) {
  std::move(callback).Run(std::move(clipboard_paste_data));
}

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

void ReplaceSameTabClipboardDataIfRequiredByPolicy(
    ui::ClipboardSequenceNumberToken seqno,
    content::ClipboardPasteData& data) {}

bool CanPopulateFindBarFromSelection(content::WebContents* web_contents) {
  return true;
}

bool ReplaceCopyFromFindBar(std::u16string_view selected_text,
                            content::WebContents* web_contents,
                            std::u16string* replacement) {
  return false;
}

void ReplacePasteToFindBar(
    content::WebContents* web_contents,
    base::OnceCallback<void(std::optional<std::u16string>)> callback) {
  std::move(callback).Run(std::nullopt);
}

}  // namespace enterprise_data_protection

namespace data_controls {

std::vector<std::u16string> LastReplacedClipboardData::GetAvailableTypes()
    const {
  return {};
}

LastReplacedClipboardData& GetLastReplacedClipboardData() {
  static base::NoDestructor<LastReplacedClipboardData> data;
  return *data;
}

}  // namespace data_controls
