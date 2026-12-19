// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/public/platform/weak_wrapper_resource_load_info_notifier.h"

#include "build/build_config.h"
#include "third_party/blink/public/mojom/loader/resource_load_info.mojom.h"

namespace blink {

WeakWrapperResourceLoadInfoNotifier::WeakWrapperResourceLoadInfoNotifier(
    blink::mojom::ResourceLoadInfoNotifier* resource_load_info_notifier)
    : resource_load_info_notifier_(resource_load_info_notifier) {
  DCHECK(resource_load_info_notifier_);
  DETACH_FROM_THREAD(thread_checker_);
}

#if BUILDFLAG(IS_ANDROID)
void WeakWrapperResourceLoadInfoNotifier::
    NotifyUpdateUserGestureCarryoverInfo() {
  DCHECK_CALLED_ON_VALID_THREAD(thread_checker_);
  resource_load_info_notifier_->NotifyUpdateUserGestureCarryoverInfo();
}
#endif

void WeakWrapperResourceLoadInfoNotifier::NotifyResourceResponseReceived(
    const url::SchemeHostPort& final_response_url,
    uint32_t cert_status,
    network::mojom::RequestDestination request_destination) {
  DCHECK_CALLED_ON_VALID_THREAD(thread_checker_);
  resource_load_info_notifier_->NotifyResourceResponseReceived(
      final_response_url, cert_status, request_destination);
}

void WeakWrapperResourceLoadInfoNotifier::NotifyResourceLoadCompleted(
    blink::mojom::ResourceLoadInfoPtr resource_load_info) {
  DCHECK_CALLED_ON_VALID_THREAD(thread_checker_);
  resource_load_info_notifier_->NotifyResourceLoadCompleted(
      std::move(resource_load_info));
}

void WeakWrapperResourceLoadInfoNotifier::Clone(
    mojo::PendingReceiver<blink::mojom::ResourceLoadInfoNotifier>
        pending_resource_load_info_notifier) {
  DCHECK_CALLED_ON_VALID_THREAD(thread_checker_);
  resource_load_info_notifier_->Clone(
      std::move(pending_resource_load_info_notifier));
}

base::WeakPtr<WeakWrapperResourceLoadInfoNotifier>
WeakWrapperResourceLoadInfoNotifier::AsWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

}  // namespace blink
