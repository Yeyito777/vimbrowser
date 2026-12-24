// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/public/cpp/bindings/lib/send_message_helper.h"

#include <tuple>
#include <utility>

#include "base/trace_event/typed_macros.h"
#include "mojo/public/cpp/bindings/lib/bindings_internal.h"
#include "mojo/public/cpp/bindings/message.h"

namespace mojo {
namespace internal {

void SendMojoMessage(MessageReceiver& receiver, Message& message) {
  uint64_t flow_id = message.GetTraceId();
  bool is_sync_non_response = message.has_flag(Message::kFlagIsSync) &&
                              !message.has_flag(Message::kFlagIsResponse);
  TRACE_EVENT_INSTANT("toplevel.flow,mojom.flow", "Send mojo message",
                      perfetto::Flow::Global(flow_id));

  std::ignore = receiver.Accept(&message);

  // If this is a sync message which has received just received a reply, connect
  // the point which received the sync reply (us) to the flow.
  if (is_sync_non_response) {
    TRACE_EVENT_INSTANT("toplevel.flow,mojom.flow", "Receive mojo sync reply",
                        perfetto::Flow::Global(flow_id));
  }
}

void SendMojoMessage(MessageReceiverWithResponder& receiver,
                     Message& message,
                     std::unique_ptr<MessageReceiver> responder) {
  uint64_t flow_id = message.GetTraceId();
  bool is_sync_non_response = message.has_flag(Message::kFlagIsSync) &&
                              !message.has_flag(Message::kFlagIsResponse);
  TRACE_EVENT_INSTANT("toplevel.flow,mojom.flow", "Send mojo message",
                      perfetto::Flow::Global(flow_id));

  std::ignore = receiver.AcceptWithResponder(&message, std::move(responder));

  // If this is a sync message which has received just received a reply, connect
  // the point which received the sync reply (us) to the flow.
  if (is_sync_non_response) {
    TRACE_EVENT_INSTANT("toplevel.flow,mojom.flow", "Receive mojo sync reply",
                        perfetto::Flow::Global(flow_id));
  }
}

void SendMojoMessageWithoutParams(MessageReceiverWithResponder& receiver,
                                  uint32_t name,
                                  uint32_t flags,
                                  uint32_t params_version,
                                  std::unique_ptr<MessageReceiver> responder) {
  Message message(name, flags, /*estimated_payload_size=*/0);
  AllocateEmptyParams(message, params_version);
  SendMojoMessage(receiver, message, std::move(responder));
}

void SendMojoMessageWithoutParams(MessageReceiver& receiver,
                                  uint32_t name,
                                  uint32_t flags,
                                  uint32_t params_version) {
  Message message(name, flags, /*estimated_payload_size=*/0);
  AllocateEmptyParams(message, params_version);
  SendMojoMessage(receiver, message);
}

void AllocateEmptyParams(Message& message, uint32_t params_version) {
  auto* header = message.payload_buffer()->AllocateAndGet<StructHeader>();
  header->num_bytes = sizeof(StructHeader);
  header->version = params_version;
}

}  // namespace internal
}  // namespace mojo
