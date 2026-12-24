// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/socket/udp_client_socket.h"

#include "base/task/single_thread_task_runner.h"
#include "build/build_config.h"
#include "net/base/net_errors.h"
#include "net/base/network_change_notifier.h"
#include "net/base/port_util.h"
#include "net/traffic_annotation/network_traffic_annotation.h"

namespace net {

namespace {

base::DictValue CreateNetLogUDPConnectParams(const IPEndPoint& address,
                                             int net_error) {
  DCHECK_NE(ERR_IO_PENDING, net_error);
  auto params = base::DictValue().Set("address", address.ToString());
  if (net_error < 0) {
    params.Set("net_error", net_error);
  }
  return params;
}

}  // namespace

UDPClientSocket::UDPClientSocket(DatagramSocket::BindType bind_type,
                                 net::NetLog* net_log,
                                 const net::NetLogSource& source)
    : net_log_(
          NetLogWithSource::Make(net_log, NetLogSourceType::UDP_CLIENT_SOCKET)),
      socket_(bind_type, net_log, net_log_.source()) {
  net_log_.BeginEventReferencingSource(NetLogEventType::SOCKET_ALIVE, source);
}

UDPClientSocket::UDPClientSocket(DatagramSocket::BindType bind_type,
                                 NetLogWithSource source_net_log)
    : net_log_(NetLogWithSource::Make(source_net_log.net_log(),
                                      NetLogSourceType::UDP_CLIENT_SOCKET)),
      socket_(bind_type, net_log_) {
  net_log_.BeginEventReferencingSource(NetLogEventType::SOCKET_ALIVE,
                                       source_net_log.source());
}

UDPClientSocket::~UDPClientSocket() {
  net_log_.EndEvent(NetLogEventType::SOCKET_ALIVE);
}

int UDPClientSocket::Connect(const IPEndPoint& address) {
  CHECK(!connect_called_);
  connect_called_ = true;
  int rv = OK;
  if (!adopted_opened_socket_) {
    rv = socket_.Open(address.GetFamily());
    net_log_.AddEventWithNetErrorCode(NetLogEventType::SOCKET_OPEN, rv);
  }
  if (rv != OK)
    return rv;
  rv = socket_.Connect(address);
  net_log_.AddEvent(NetLogEventType::SOCKET_CONNECT,
                    [&] { return CreateNetLogUDPConnectParams(address, rv); });
  return rv;
}

int UDPClientSocket::ConnectAsync(const IPEndPoint& address,
                                  CompletionOnceCallback callback) {
  DCHECK(callback);
  return Connect(address);
}

void UDPClientSocket::ApplySocketTag(const SocketTag& tag) {
  socket_.ApplySocketTag(tag);
}

int UDPClientSocket::Read(IOBuffer* buf,
                          int buf_len,
                          CompletionOnceCallback callback) {
  return socket_.Read(buf, buf_len, std::move(callback));
}

int UDPClientSocket::Write(
    IOBuffer* buf,
    int buf_len,
    CompletionOnceCallback callback,
    const NetworkTrafficAnnotationTag& traffic_annotation) {
  return socket_.Write(buf, buf_len, std::move(callback), traffic_annotation);
}

void UDPClientSocket::Close() {
  socket_.Close();
  adopted_opened_socket_ = false;
}

int UDPClientSocket::GetPeerAddress(IPEndPoint* address) const {
  return socket_.GetPeerAddress(address);
}

int UDPClientSocket::GetLocalAddress(IPEndPoint* address) const {
  return socket_.GetLocalAddress(address);
}

int UDPClientSocket::SetReceiveBufferSize(int32_t size) {
  return socket_.SetReceiveBufferSize(size);
}

int UDPClientSocket::SetSendBufferSize(int32_t size) {
  return socket_.SetSendBufferSize(size);
}

int UDPClientSocket::SetDoNotFragment() {
  return socket_.SetDoNotFragment();
}

int UDPClientSocket::SetRecvTos() {
  return socket_.SetRecvTos();
}

int UDPClientSocket::SetTos(DiffServCodePoint dscp, EcnCodePoint ecn) {
  return socket_.SetTos(dscp, ecn);
}

void UDPClientSocket::SetMsgConfirm(bool confirm) {
  socket_.SetMsgConfirm(confirm);
}

const NetLogWithSource& UDPClientSocket::NetLog() const {
  return socket_.NetLog();
}

void UDPClientSocket::UseNonBlockingIO() {
}

int UDPClientSocket::SetMulticastInterface(uint32_t interface_index) {
  return socket_.SetMulticastInterface(interface_index);
}

void UDPClientSocket::EnableRecvOptimization() {
  socket_.enable_experimental_recv_optimization();
}

void UDPClientSocket::SetIOSNetworkServiceType(int ios_network_service_type) {
  socket_.SetIOSNetworkServiceType(ios_network_service_type);
}

int UDPClientSocket::AdoptOpenedSocket(AddressFamily address_family,
                                       SocketDescriptor socket) {
  int rv = socket_.AdoptOpenedSocket(address_family, socket);
  if (rv == OK) {
    adopted_opened_socket_ = true;
  }
  return rv;
}

DscpAndEcn UDPClientSocket::GetLastTos() const {
  return socket_.GetLastTos();
}

}  // namespace net
