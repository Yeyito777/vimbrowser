// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/fenced_frame/fenced_document_data.h"

#include "base/functional/callback.h"
#include "content/public/browser/document_user_data.h"

namespace content {

DOCUMENT_USER_DATA_KEY_IMPL(FencedDocumentData);

FencedDocumentData::~FencedDocumentData() = default;

FencedDocumentData::FencedDocumentData(RenderFrameHost* rfh)
    : DocumentUserData(rfh) {}

void FencedDocumentData::RunDisabledUntrustedNetworkCallbacks() {
  for (auto& callback : on_disabled_untrusted_network_callbacks_) {
    if (!callback.is_null()) {
      std::move(callback).Run();
    }
  }
  on_disabled_untrusted_network_callbacks_.clear();
}

}  // namespace content
