// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/base/connection_endpoint_metadata.h"

#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/values.h"

namespace net {

namespace {
const char kSupportedProtocolAlpnsKey[] = "supported_protocol_alpns";
const char kEchConfigListKey[] = "ech_config_list";
const char kTargetNameKey[] = "target_name";
const char kTrustAnchorIDsKey[] = "trust_anchor_ids_list";
}  // namespace

ConnectionEndpointMetadata::ConnectionEndpointMetadata() = default;

ConnectionEndpointMetadata::ConnectionEndpointMetadata(
    std::vector<std::string> supported_protocol_alpns,
    EchConfigList ech_config_list,
    std::string target_name,
    std::vector<std::vector<uint8_t>> trust_anchor_ids)
    : supported_protocol_alpns(std::move(supported_protocol_alpns)),
      ech_config_list(std::move(ech_config_list)),
      target_name(std::move(target_name)),
      trust_anchor_ids(std::move(trust_anchor_ids)) {}

ConnectionEndpointMetadata::~ConnectionEndpointMetadata() = default;
ConnectionEndpointMetadata::ConnectionEndpointMetadata(
    const ConnectionEndpointMetadata&) = default;
ConnectionEndpointMetadata::ConnectionEndpointMetadata(
    ConnectionEndpointMetadata&&) = default;

bool ConnectionEndpointMetadata::operator<(
    const ConnectionEndpointMetadata& other) const {
  return std::tie(supported_protocol_alpns, ech_config_list, target_name,
                  trust_anchor_ids) <
         std::tie(other.supported_protocol_alpns, other.ech_config_list,
                  other.target_name, other.trust_anchor_ids);
}

base::Value ConnectionEndpointMetadata::ToValue() const {
  base::DictValue dict;

  base::ListValue alpns_list;
  for (const std::string& alpn : supported_protocol_alpns) {
    alpns_list.Append(alpn);
  }
  dict.Set(kSupportedProtocolAlpnsKey, std::move(alpns_list));

  dict.Set(kEchConfigListKey, base::Base64Encode(ech_config_list));

  if (!target_name.empty()) {
    dict.Set(kTargetNameKey, target_name);
  }

  base::ListValue trust_anchor_ids_list;
  for (const auto& tai : trust_anchor_ids) {
    trust_anchor_ids_list.Append(base::Base64Encode(tai));
  }
  if (!trust_anchor_ids_list.empty()) {
    dict.Set(kTrustAnchorIDsKey, std::move(trust_anchor_ids_list));
  }

  return base::Value(std::move(dict));
}

}  // namespace net
