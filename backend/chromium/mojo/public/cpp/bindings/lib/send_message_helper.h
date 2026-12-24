// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MOJO_PUBLIC_CPP_BINDINGS_LIB_SEND_MESSAGE_HELPER_H_
#define MOJO_PUBLIC_CPP_BINDINGS_LIB_SEND_MESSAGE_HELPER_H_

#include <stdint.h>

#include <memory>

#include "base/component_export.h"

namespace mojo {

class Message;
class MessageReceiver;
class MessageReceiverWithResponder;

namespace internal {

// Helpers to send a given mojo message to a given receiver.
// Extracted in a separate function to ensure that operations like emitting
// trace events can be performed without affecting the binary size of the
// generated bindings.
COMPONENT_EXPORT(MOJO_CPP_BINDINGS_BASE)
void SendMojoMessage(MessageReceiverWithResponder& receiver,
                     Message& message,
                     std::unique_ptr<MessageReceiver> responder);

COMPONENT_EXPORT(MOJO_CPP_BINDINGS_BASE)
void SendMojoMessage(MessageReceiver& receiver, Message& message);

// Same as above for a message with the given name and flags whose parameters
// struct has no fields. `params_version` is the version of that struct.
COMPONENT_EXPORT(MOJO_CPP_BINDINGS_BASE)
void SendMojoMessageWithoutParams(MessageReceiverWithResponder& receiver,
                                  uint32_t name,
                                  uint32_t flags,
                                  uint32_t params_version,
                                  std::unique_ptr<MessageReceiver> responder);

COMPONENT_EXPORT(MOJO_CPP_BINDINGS_BASE)
void SendMojoMessageWithoutParams(MessageReceiver& receiver,
                                  uint32_t name,
                                  uint32_t flags,
                                  uint32_t params_version);

// Adds a parameters struct without fields to `message`, which must be empty.
COMPONENT_EXPORT(MOJO_CPP_BINDINGS_BASE)
void AllocateEmptyParams(Message& message, uint32_t params_version);

}  // namespace internal
}  // namespace mojo

#endif  // MOJO_PUBLIC_CPP_BINDINGS_LIB_SEND_MESSAGE_HELPER_H_
