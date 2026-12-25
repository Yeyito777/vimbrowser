// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/core/broker.h"

#include <fcntl.h>
#include <unistd.h>

#include <utility>
#include <vector>

#include "base/logging.h"
#include "base/memory/platform_shared_memory_region.h"
#include "mojo/core/broker_messages.h"
#include "mojo/core/channel.h"
#include "mojo/core/platform_handle_utils.h"
#include "mojo/public/cpp/platform/socket_utils_posix.h"

namespace mojo {
namespace core {

namespace {

// Waits for a BUFFER_RESPONSE with `num_handles` handles. Returns null on
// error.
std::unique_ptr<BrokerMessage> WaitForBufferResponse(
    int socket_fd,
    size_t num_handles,
    BufferResponseData** data,
    std::vector<PlatformHandle>* incoming_handles) {
  auto message =
      BrokerMessage::Create(BrokerMessageType::BUFFER_RESPONSE, data);
  std::vector<base::ScopedFD> incoming_fds;
  ssize_t read_result =
      SocketRecvmsg(socket_fd, const_cast<void*>(message->data()),
                    message->data_num_bytes(), &incoming_fds, true /* block */);
  bool error = false;
  if (read_result < 0) {
    PLOG(ERROR) << "Recvmsg error";
    error = true;
  } else if (static_cast<size_t>(read_result) != message->data_num_bytes()) {
    LOG(ERROR) << "Invalid node channel message";
    error = true;
  } else if (incoming_fds.size() != num_handles) {
    DLOG(ERROR) << "Received unexpected number of handles";
    error = true;
  }

  if (error) {
    return nullptr;
  }

  const BrokerMessageHeader* header =
      reinterpret_cast<const BrokerMessageHeader*>(message->mutable_payload());
  if (header->type != BrokerMessageType::BUFFER_RESPONSE) {
    LOG(ERROR) << "Unexpected message";
    return nullptr;
  }

  incoming_handles->reserve(incoming_fds.size());
  for (size_t i = 0; i < incoming_fds.size(); ++i) {
    incoming_handles->emplace_back(std::move(incoming_fds[i]));
  }

  return message;
}

}  // namespace

Broker::Broker(PlatformHandle handle) : sync_channel_(std::move(handle)) {
  CHECK(sync_channel_.is_valid());

  int fd = sync_channel_.GetFD().get();
  // Mark the channel as blocking.
  int flags = fcntl(fd, F_GETFL);
  PCHECK(flags != -1);
  flags = fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
  PCHECK(flags != -1);
}

Broker::~Broker() = default;

base::subtle::PlatformSharedMemoryRegion Broker::GetSharedMemoryRegion(
    base::subtle::PlatformSharedMemoryRegion::Mode mode,
    size_t num_bytes) {
  using Mode = base::subtle::PlatformSharedMemoryRegion::Mode;
  CHECK_NE(mode, Mode::kReadOnly);
  const bool unsafe = mode == Mode::kUnsafe;

  base::AutoLock lock(lock_);

  BufferRequestData* buffer_request;
  auto out_message =
      BrokerMessage::Create(BrokerMessageType::BUFFER_REQUEST, &buffer_request);
  buffer_request->size = num_bytes;
  buffer_request->unsafe = unsafe;
  ssize_t write_result =
      SocketWrite(sync_channel_.GetFD().get(), out_message->data(),
                  out_message->data_num_bytes());
  if (write_result < 0) {
    PLOG(ERROR) << "Error sending sync broker message";
    return {};
  } else if (static_cast<size_t>(write_result) !=
             out_message->data_num_bytes()) {
    LOG(ERROR) << "Error sending complete broker message";
    return {};
  }

  std::vector<PlatformHandle> handles;
  BufferResponseData* data;
  std::unique_ptr<BrokerMessage> message =
      WaitForBufferResponse(sync_channel_.GetFD().get(),
                            /*num_handles=*/unsafe ? 1 : 2, &data, &handles);
  if (!message) {
    return {};
  }

  std::optional<base::UnguessableToken> guid =
      base::UnguessableToken::Deserialize(data->guid_high, data->guid_low);
  if (!guid.has_value()) {
    return {};
  }
  return base::subtle::PlatformSharedMemoryRegion::Take(
      CreateSharedMemoryRegionHandleFromPlatformHandles(
          std::move(handles[0]),
          unsafe ? PlatformHandle() : std::move(handles[1])),
      mode, num_bytes, guid.value());
}

}  // namespace core
}  // namespace mojo
