// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/core/broker_host.h"

#include <fcntl.h>

#include <algorithm>
#include <array>
#include <utility>

#include "base/compiler_specific.h"
#include "base/logging.h"
#include "base/memory/platform_shared_memory_region.h"
#include "base/memory/ref_counted.h"
#include "base/task/single_thread_task_runner.h"
#include "build/build_config.h"
#include "mojo/core/broker_messages.h"
#include "mojo/core/ipcz_driver/envelope.h"
#include "mojo/core/platform_handle_utils.h"

namespace mojo {
namespace core {

BrokerHost::BrokerHost(PlatformChannelEndpoint endpoint) {
  base::CurrentThread::Get()->AddDestructionObserver(this);
  CHECK(endpoint.is_valid());
  channel_ = Channel::Create(this, std::move(endpoint),
                             base::SingleThreadTaskRunner::GetCurrentDefault());
  channel_->Start();
}

BrokerHost::~BrokerHost() {
  // We're always destroyed on the creation thread, which is the IO thread.
  base::CurrentThread::Get()->RemoveDestructionObserver(this);

  if (channel_) {
    channel_->ShutDown();
  }
}

void BrokerHost::OnBufferRequest(uint32_t num_bytes, bool unsafe) {
  using Region = base::subtle::PlatformSharedMemoryRegion;
  Region region = unsafe ? Region::CreateUnsafe(num_bytes)
                         : Region::CreateWritable(num_bytes);

#if BUILDFLAG(IS_LINUX)
  if (unsafe && region.IsValid()) {
    // The client gets a descriptor of memory that other processes map. Where
    // the memory can be sealed, fix its size, or the client could take pages
    // away from the others, and refuse more seals, or it could make mapping it
    // fail. A file in /dev/shm can't be sealed by anyone: this does nothing.
    fcntl(region.GetPlatformHandle().fd, F_ADD_SEALS,
          F_SEAL_SEAL | F_SEAL_SHRINK | F_SEAL_GROW);
  }
#endif

  std::vector<PlatformHandle> handles;
  handles.reserve(2);
  if (region.IsValid()) {
    std::array<PlatformHandle, 2> h;
    ExtractPlatformHandlesFromSharedMemoryRegionHandle(
        region.PassPlatformHandle(), &h[0], &h[1]);
    handles.emplace_back(std::move(h[0]));
    DCHECK_EQ(h[1].is_valid(), !unsafe);
    if (!unsafe) {
      handles.emplace_back(std::move(h[1]));
    }
  }

  BufferResponseData* response;
  auto message =
      BrokerMessage::Create(BrokerMessageType::BUFFER_RESPONSE, &response);
  if (handles.empty()) {
    response->guid_high = 0;
    response->guid_low = 0;
  } else {
    const base::UnguessableToken& guid = region.GetGUID();
    response->guid_high = guid.GetHighForSerialization();
    response->guid_low = guid.GetLowForSerialization();
    message->SetHandles(std::move(handles));
  }

  channel_->Write(std::move(message));
}

void BrokerHost::OnChannelMessage(
    const void* payload,
    size_t payload_size,
    std::vector<PlatformHandle> handles,
    scoped_refptr<ipcz_driver::Envelope> envelope) {
  if (payload_size < sizeof(BrokerMessageHeader)) {
    return;
  }

  const BrokerMessageHeader* header =
      static_cast<const BrokerMessageHeader*>(payload);
  switch (header->type) {
    case BrokerMessageType::BUFFER_REQUEST:
      if (payload_size ==
          sizeof(BrokerMessageHeader) + sizeof(BufferRequestData)) {
        const BufferRequestData* request =
            reinterpret_cast<const BufferRequestData*>(UNSAFE_TODO(header + 1));
        OnBufferRequest(request->size, request->unsafe != 0);
      }
      break;

    default:
      DLOG(ERROR) << "Unexpected broker message type: " << header->type;
      break;
  }
}

void BrokerHost::OnChannelError(Channel::Error error) {
  delete this;
}

void BrokerHost::WillDestroyCurrentMessageLoop() {
  delete this;
}

}  // namespace core
}  // namespace mojo
