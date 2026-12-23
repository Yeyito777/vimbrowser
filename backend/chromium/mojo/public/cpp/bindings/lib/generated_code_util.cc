// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/public/cpp/bindings/lib/generated_code_util.h"

#include "base/trace_event/trace_event.h"
#include "base/trace_event/typed_macros.h"
#include "mojo/public/cpp/bindings/lib/control_message_handler.h"
#include "mojo/public/cpp/bindings/lib/validation_context.h"
#include "mojo/public/cpp/bindings/lib/validation_util.h"
#include "mojo/public/cpp/bindings/message.h"

namespace mojo {
namespace internal {

namespace {

GenericValidationInfo FindMethod(const InterfaceInfo& info, uint32_t name) {
  if (name < info.packed_methods.size()) {
    return info.packed_methods[name];
  }
  for (const auto& [ordinal, method] : info.sparse_methods) {
    if (ordinal == name) {
      return method;
    }
  }
  return {nullptr, nullptr};
}

}  // namespace

bool ValidateRequest(const InterfaceInfo& info, Message* message) {
  if (!message->is_serialized() ||
      ControlMessageHandler::IsControlMessage(message)) {
    return true;
  }

  ValidationContext validation_context(message, info.name,
                                       ValidationContext::kRequestValidator);

  const auto entry = FindMethod(info, message->header()->name);
  if (!entry.request_validator) {
    ReportValidationError(&validation_context,
                          VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD);
    return false;
  }

  const bool message_is_request =
      entry.response_validator ? ValidateMessageIsRequestExpectingResponse(
                                     message, &validation_context)
                               : ValidateMessageIsRequestWithoutResponse(
                                     message, &validation_context);
  if (!message_is_request) {
    return false;
  }

  return entry.request_validator(message->payload(), &validation_context);
}

bool ValidateResponse(const InterfaceInfo& info, Message* message) {
  if (!info.has_callbacks) {
    TRACE_EVENT(TRACE_DISABLED_BY_DEFAULT("mojom"),
                "PassThroughFilter::Accept");
    return true;
  }

  if (!message->is_serialized() ||
      ControlMessageHandler::IsControlMessage(message)) {
    return true;
  }

  ValidationContext validation_context(message, info.name,
                                       ValidationContext::kResponseValidator);

  if (!ValidateMessageIsResponse(message, &validation_context)) {
    return false;
  }

  const auto entry = FindMethod(info, message->header()->name);
  if (!entry.response_validator) {
    ReportValidationError(&validation_context,
                          VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD);
    return false;
  }

  return entry.response_validator(message->payload(), &validation_context);
}

}  // namespace internal
}  // namespace mojo
