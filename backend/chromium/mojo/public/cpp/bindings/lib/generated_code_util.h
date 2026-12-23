// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MOJO_PUBLIC_CPP_BINDINGS_LIB_GENERATED_CODE_UTIL_H_
#define MOJO_PUBLIC_CPP_BINDINGS_LIB_GENERATED_CODE_UTIL_H_

#include <stdint.h>

#include <utility>

#include "base/component_export.h"
#include "base/containers/span.h"
#include "mojo/public/cpp/bindings/message_metadata_helpers.h"

namespace mojo {

class Message;

namespace internal {

class ValidationContext;

struct GenericValidationInfo {
  // Non-null, unless this corresponds to a non-existent method.
  bool (*request_validator)(const void* data, ValidationContext*);

  // Non-null, unless this corresponds to a method that does not expect a
  // response.
  bool (*response_validator)(const void* data, ValidationContext*);
};

// Everything the bindings need to know about an interface, except for its C++
// types. Generated code defines one constant-initialized instance for each
// interface, and endpoints refer to it for as long as they live.
struct InterfaceInfo {
  const char* name;
  MessageToMethodInfoCallback method_info;
  MessageToMethodNameCallback method_name;

  // At most one of these is non-empty. `packed_methods` is indexed by method
  // ordinal. `sparse_methods` pairs each ordinal with its entry.
  base::span<const GenericValidationInfo> packed_methods;
  base::span<const std::pair<uint32_t, GenericValidationInfo>> sparse_methods;

  base::span<const uint32_t> sync_method_ordinals;
  uint32_t version;

  // Whether any method expects a response.
  bool has_callbacks;
  bool passes_associated_kinds;
  bool has_uninterruptable_methods;
};

// Validates the header and payload of a message sent to an implementation of
// the interface.
COMPONENT_EXPORT(MOJO_CPP_BINDINGS)
bool ValidateRequest(const InterfaceInfo& info, Message* message);

// Validates the header and payload of a response sent to a caller of the
// interface. There is nothing to check responses against when no method
// expects one. InterfaceEndpointClient rejects those without a pending request.
COMPONENT_EXPORT(MOJO_CPP_BINDINGS)
bool ValidateResponse(const InterfaceInfo& info, Message* message);

}  // namespace internal
}  // namespace mojo

#endif  // MOJO_PUBLIC_CPP_BINDINGS_LIB_GENERATED_CODE_UTIL_H_
