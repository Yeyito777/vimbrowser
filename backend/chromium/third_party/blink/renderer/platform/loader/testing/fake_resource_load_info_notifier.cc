// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/loader/testing/fake_resource_load_info_notifier.h"

#include "third_party/blink/public/mojom/loader/resource_load_info.mojom.h"

namespace blink {

FakeResourceLoadInfoNotifier::FakeResourceLoadInfoNotifier() = default;
FakeResourceLoadInfoNotifier::~FakeResourceLoadInfoNotifier() = default;

#if BUILDFLAG(IS_ANDROID)
void FakeResourceLoadInfoNotifier::NotifyUpdateUserGestureCarryoverInfo() {}
#endif  // BUILDFLAG(IS_ANDROID)

void FakeResourceLoadInfoNotifier::NotifyResourceResponseReceived(
    const url::SchemeHostPort& final_url,
    uint32_t cert_status,
    network::mojom::RequestDestination request_destination) {}

void FakeResourceLoadInfoNotifier::NotifyResourceLoadCompleted(
    blink::mojom::ResourceLoadInfoPtr resource_load_info) {
  resource_load_info_ = std::move(resource_load_info);
}

void FakeResourceLoadInfoNotifier::Clone(
    mojo::PendingReceiver<blink::mojom::ResourceLoadInfoNotifier>
        pending_resource_load_info_notifier) {}

std::string FakeResourceLoadInfoNotifier::GetMimeType() {
  return resource_load_info_->mime_type;
}

}  // namespace blink
