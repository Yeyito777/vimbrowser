// Copyright 2026 The vimbrowser Authors. All rights reserved.

#include "mojo/public/cpp/bindings/lib/message_fragment.h"

namespace mojo::internal {

void EncodeFragmentPointer(Message& message, size_t index, uint64_t* offset) {
  EncodePointer(index == kInvalidFragmentIndex
                    ? nullptr
                    : message.payload_buffer()->Get<void>(index),
                offset);
}

}  // namespace mojo::internal
