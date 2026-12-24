// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/digital_credentials/digital_identity_request_impl.h"

#include <optional>
#include <utility>

#include "base/values.h"
#include "content/browser/webid/flags.h"
#include "content/public/browser/render_frame_host.h"
#include "mojo/public/cpp/bindings/message.h"

using blink::mojom::RequestDigitalIdentityStatus;

namespace content {

namespace {

constexpr char kFencedFrameError[] =
    "DigitalIdentityRequest should not be allowed in fenced frame trees.";

}  // namespace

// static
void DigitalIdentityRequestImpl::CreateInstance(
    RenderFrameHost& host,
    mojo::PendingReceiver<blink::mojom::DigitalIdentityRequest> receiver) {
  // DigitalIdentityRequestImpl owns itself. It will self-destruct when a mojo
  // interface error occurs, the RenderFrameHost is deleted, or the
  // RenderFrameHost navigates to a new document.
  new DigitalIdentityRequestImpl(host, std::move(receiver));
}

DigitalIdentityRequestImpl::DigitalIdentityRequestImpl(
    RenderFrameHost& host,
    mojo::PendingReceiver<blink::mojom::DigitalIdentityRequest> receiver)
    : DocumentService(host, std::move(receiver)) {}

DigitalIdentityRequestImpl::~DigitalIdentityRequestImpl() = default;

void DigitalIdentityRequestImpl::Get(
    std::vector<blink::mojom::DigitalCredentialGetRequestPtr>
        digital_credential_requests,
    GetCallback callback) {
  RequestDigitalIdentityStatus status = RequestDigitalIdentityStatus::kError;
  if (webid::IsDigitalCredentialsEnabled()) {
    if (render_frame_host().IsNestedWithinFencedFrame()) {
      mojo::ReportBadMessage(kFencedFrameError);
      return;
    }
    if (digital_credential_requests.empty()) {
      status = RequestDigitalIdentityStatus::kErrorNoRequests;
    }
  }
  std::move(callback).Run(status, /*protocol=*/std::nullopt,
                          /*token=*/base::Value());
}

void DigitalIdentityRequestImpl::Create(
    std::vector<blink::mojom::DigitalCredentialCreateRequestPtr>
        digital_credential_requests,
    CreateCallback callback) {
  RequestDigitalIdentityStatus status = RequestDigitalIdentityStatus::kError;
  if (webid::IsDigitalCredentialsCreationEnabled()) {
    if (render_frame_host().IsNestedWithinFencedFrame()) {
      mojo::ReportBadMessage(kFencedFrameError);
      return;
    }
    if (digital_credential_requests.empty()) {
      status = RequestDigitalIdentityStatus::kErrorNoRequests;
    }
  }
  std::move(callback).Run(status, /*protocol=*/std::nullopt,
                          /*token=*/base::Value());
}

void DigitalIdentityRequestImpl::Abort() {
  // The request was answered before this message arrived.
}

}  // namespace content
