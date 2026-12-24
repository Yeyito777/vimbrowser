// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/network/devtools_durable_msg.h"

#include "mojo/public/cpp/base/big_buffer.h"

namespace network {

DevtoolsDurableMessage::DevtoolsDurableMessage(
    std::string request_id,
    DevtoolsDurableMessageAccountingDelegate& accounting_delegate)
    : request_id_(std::move(request_id)),
      accounting_delegate_(accounting_delegate) {}

DevtoolsDurableMessage::~DevtoolsDurableMessage() {
  accounting_delegate_->WillRemoveBytes(*this);
  accounting_delegate_->WillDestroyMessage(*this);
}

void DevtoolsDurableMessage::AddBytes(base::span<const uint8_t> bytes) {
  CHECK(!is_complete_);
  base::WeakPtr<DevtoolsDurableMessage> self = GetWeakPtr();
  accounting_delegate_->WillAddBytes(*this, bytes.size());
  if (!self) {
    return;
  }

  bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
}

mojo_base::BigBuffer DevtoolsDurableMessage::Retrieve() const {
  CHECK(is_complete_);

  return mojo_base::BigBuffer(bytes_);
}

void DevtoolsDurableMessage::MarkComplete() {
  is_complete_ = true;
}

}  // namespace network
