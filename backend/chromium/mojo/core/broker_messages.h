// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MOJO_CORE_BROKER_MESSAGES_H_
#define MOJO_CORE_BROKER_MESSAGES_H_

#include <memory>
#include <vector>

#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "mojo/core/channel.h"
#include "mojo/public/cpp/platform/platform_handle.h"

namespace mojo {
namespace core {

#pragma pack(push, 1)

enum BrokerMessageType : uint32_t {
  BUFFER_REQUEST,
  BUFFER_RESPONSE,
};

struct BrokerMessageHeader {
  BrokerMessageType type;
  uint32_t padding;
};

static_assert(IsAlignedForChannelMessage(sizeof(BrokerMessageHeader)),
              "Invalid header size.");

struct BufferRequestData {
  uint32_t size;
  // 1 for memory that never becomes read-only (UnsafeSharedMemoryRegion). The
  // response has one handle then. 0 for a writable region, which has two.
  uint32_t unsafe;
};

struct BufferResponseData {
  uint64_t guid_high;
  uint64_t guid_low;
};

#pragma pack(pop)

// A message between a Broker and its BrokerHost. Only the header is zeroed; the
// caller fills in the payload.
class BrokerMessage final : public Channel::Message {
 public:
  explicit BrokerMessage(size_t payload_size)
      : data_(Channel::AlignedBuffer::Uninit(sizeof(Header) + payload_size)) {
    size_ = data_.size();
    header() = {.num_bytes = base::checked_cast<uint32_t>(size_)};
  }

  template <typename T>
  static std::unique_ptr<BrokerMessage> Create(BrokerMessageType type,
                                               T** out_data) {
    auto message = std::make_unique<BrokerMessage>(sizeof(BrokerMessageHeader) +
                                                   sizeof(T));
    *reinterpret_cast<BrokerMessageHeader*>(message->mutable_payload()) = {
        .type = type, .padding = 0};
    *out_data = reinterpret_cast<T*>(
        message->data_.subspan(sizeof(Header) + sizeof(BrokerMessageHeader))
            .data());
    return message;
  }

  // Channel::Message:
  base::span<const char> data_span() const override { return data_; }
  std::vector<PlatformHandle> TakeHandles() override {
    return std::move(handles_);
  }

  void SetHandles(std::vector<PlatformHandle> handles) {
    header().num_handles = base::checked_cast<uint16_t>(handles.size());
    handles_ = std::move(handles);
  }

  void* mutable_payload() { return data_.subspan(sizeof(Header)).data(); }

 private:
  Header& header() { return *reinterpret_cast<Header*>(data_.data()); }

  Channel::AlignedBuffer data_;
  std::vector<PlatformHandle> handles_;
};

}  // namespace core
}  // namespace mojo

#endif  // MOJO_CORE_BROKER_MESSAGES_H_
