// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_NETWORK_DEVTOOLS_DURABLE_MSG_WRITER_H_
#define SERVICES_NETWORK_DEVTOOLS_DURABLE_MSG_WRITER_H_

#include <vector>

#include "base/component_export.h"
#include "base/containers/span.h"

namespace network {

// Interface for a Durable Message writer, that will be passed into a URLLoader
// to collect response bodies for DevTools Durable Message collection.
// Typical implementation of this interface are handed over to URLLoader as
// WeakPtrs, to allow eviction when collector determines that the message can
// no longer be collected within allowed limits.
class COMPONENT_EXPORT(NETWORK_SERVICE) DevtoolsDurableMessageWriter {
 public:
  virtual ~DevtoolsDurableMessageWriter() = default;

  // Adds decoded bytes to the message.
  virtual void AddBytes(base::span<const uint8_t> bytes) = 0;

  // Mark that this message has completed writing. This usually means the
  // message will be available for retrieval by the Durable Message collector.
  virtual void MarkComplete() = 0;
};

}  // namespace network

#endif  // SERVICES_NETWORK_DEVTOOLS_DURABLE_MSG_WRITER_H_
