// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/public/cpp/bindings/lib/proxy_to_responder.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/task/thread_pool/thread_pool_instance.h"
#include "mojo/public/cpp/bindings/lib/send_message_helper.h"
#include "mojo/public/cpp/bindings/message.h"

namespace mojo {
namespace internal {

#if DCHECK_IS_ON()
namespace {

void OnIsConnectedComplete(const char* callback_name, bool connected) {
  DCHECK(!connected)
      << callback_name << " was destroyed without first either being run or "
      << "its corresponding binding being closed. It is an error to drop "
      << "response callbacks which still correspond to an open interface pipe.";
}

}  // namespace
#endif

ProxyToResponder::ProxyToResponder(
    const Message& message,
    std::unique_ptr<MessageReceiverWithStatus> responder,
    const char* callback_name)
    : responder_(std::move(responder)),
      request_id_(message.request_id()),
      trace_nonce_(message.header()->trace_nonce),
      is_sync_(message.has_flag(Message::kFlagIsSync)) {
#if DCHECK_IS_ON()
  callback_name_ = callback_name;
#endif
}

ProxyToResponder::ProxyToResponder(ProxyToResponder&& other) = default;

ProxyToResponder::~ProxyToResponder() {
#if DCHECK_IS_ON()
  if (responder_) {
    // If we're being destroyed without being run, we want to ensure the
    // binding endpoint has been closed. This checks for that asynchronously.
    // Instantiate a ScopedFizzleBlockShutdownTasks to allow this request to
    // fizzle if this happens after shutdown and the endpoint is bound to a
    // BLOCK_SHUTDOWN sequence.
    base::ThreadPoolInstance::ScopedFizzleBlockShutdownTasks fizzler;
    responder_->IsConnectedAsync(
        base::BindOnce(&OnIsConnectedComplete, callback_name_));
  }
#endif
}

void ProxyToResponder::Send(Message& message) {
  message.set_request_id(request_id_);
  message.set_trace_nonce(trace_nonce_);
  SendMojoMessage(*responder_, message);
  // SendMojoMessage() fails silently if the responder connection is closed,
  // or if the message is malformed.
  //
  // TODO(darin): If Accept() returns false due to a malformed message, that
  // may be good reason to close the connection. However, we don't have a
  // way to do that from here. We should add a way.
  responder_ = nullptr;
}

void ProxyToResponder::SendWithoutParams(uint32_t name,
                                         uint32_t flags,
                                         uint32_t params_version) {
  Message message(name, flags, /*estimated_payload_size=*/0);
  AllocateEmptyParams(message, params_version);
  Send(message);
}

}  // namespace internal
}  // namespace mojo
