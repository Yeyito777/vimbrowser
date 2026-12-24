// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MOJO_PUBLIC_CPP_BINDINGS_LIB_PROXY_TO_RESPONDER_H_
#define MOJO_PUBLIC_CPP_BINDINGS_LIB_PROXY_TO_RESPONDER_H_

#include <cstdint>
#include <memory>

#include "base/component_export.h"
#include "base/dcheck_is_on.h"

namespace mojo {

class Message;
class MessageReceiverWithStatus;

namespace internal {

// Owns the reply path of a request which expects a response. Generated code
// binds this by value into the callback handed to the implementation. Dropping
// it without calling Send() closes the pipe, so that the caller knows to stop
// waiting for a reply.
class COMPONENT_EXPORT(MOJO_CPP_BINDINGS_BASE) ProxyToResponder {
 public:
  // `callback_name` must have static storage duration. It names the callback
  // type in the DCHECK for replies dropped while still connected.
  ProxyToResponder(const Message& message,
                   std::unique_ptr<MessageReceiverWithStatus> responder,
                   const char* callback_name);
  ProxyToResponder(ProxyToResponder&& other);
  ProxyToResponder& operator=(ProxyToResponder&&) = delete;
  ~ProxyToResponder();

  bool is_sync() const { return is_sync_; }

  // Completes `message` as the response to the original request, sends it, and
  // releases the responder.
  void Send(Message& message);

  // Same as above for a response with the given name and flags whose parameters
  // struct has no fields. `params_version` is the version of that struct.
  void SendWithoutParams(uint32_t name,
                         uint32_t flags,
                         uint32_t params_version);

 private:
  std::unique_ptr<MessageReceiverWithStatus> responder_;
  uint64_t request_id_;
  uint32_t trace_nonce_;
  bool is_sync_;
#if DCHECK_IS_ON()
  const char* callback_name_;
#endif
};

}  // namespace internal
}  // namespace mojo

#endif  // MOJO_PUBLIC_CPP_BINDINGS_LIB_PROXY_TO_RESPONDER_H_
