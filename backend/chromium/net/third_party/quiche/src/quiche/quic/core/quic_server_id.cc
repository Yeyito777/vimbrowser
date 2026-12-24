// Copyright 2014 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "quiche/quic/core/quic_server_id.h"

#include <optional>
#include <string>
#include <tuple>
#include <utility>

#include "absl/strings/match.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#include "quiche/common/platform/api/quiche_googleurl.h"
#include "quiche/common/platform/api/quiche_logging.h"

namespace quic {

QuicServerId::QuicServerId() : QuicServerId("", 0) {}

QuicServerId::QuicServerId(std::string host, uint16_t port)
    : host_(host), port_(port), cache_key_(absl::StrCat(host, ":", port)) {}

QuicServerId::QuicServerId(std::string host, uint16_t port,
                           std::string cache_key)
    : host_(std::move(host)), port_(port), cache_key_(std::move(cache_key)) {}

QuicServerId::~QuicServerId() {}

bool QuicServerId::operator<(const QuicServerId& other) const {
  return std::tie(port_, host_, cache_key_) <
         std::tie(other.port_, other.host_, other.cache_key_);
}

bool QuicServerId::operator==(const QuicServerId& other) const {
  return host_ == other.host_ && port_ == other.port_ &&
         cache_key_ == other.cache_key_;
}

bool QuicServerId::operator!=(const QuicServerId& other) const {
  return !(*this == other);
}

std::string QuicServerId::ToHostPortString() const {
  return absl::StrCat(GetHostWithIpv6Brackets(), ":", port_);
}

std::string QuicServerId::GetHostWithIpv6Brackets() const {
  if (!absl::StrContains(host_, ':') || host_.length() <= 2 ||
      (host_.front() == '[' && host_.back() == ']')) {
    return host_;
  } else {
    return absl::StrCat("[", host_, "]");
  }
}

}  // namespace quic
