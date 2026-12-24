// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/spdy/spdy_session_key.h"

#include <iostream>
#include <optional>
#include <tuple>

#include "base/feature_list.h"
#include "base/logging.h"
#include "base/trace_event/memory_usage_estimator.h"
#include "net/base/features.h"
#include "net/base/host_port_pair.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_string_util.h"
#include "net/base/session_usage.h"
#include "net/dns/public/secure_dns_policy.h"

namespace net {

SpdySessionKey::SpdySessionKey() = default;

SpdySessionKey::SpdySessionKey(
    const HostPortPair& host_port_pair,
    PrivacyMode privacy_mode,
    const ProxyChain& proxy_chain,
    SessionUsage session_usage,
    const NetworkAnonymizationKey& network_anonymization_key,
    SecureDnsPolicy secure_dns_policy,
    bool disable_cert_verification_network_fetches)
    : host_port_pair_(host_port_pair),
      privacy_mode_(privacy_mode),
      proxy_chain_(proxy_chain),
      session_usage_(session_usage),
      network_anonymization_key_(
          NetworkAnonymizationKey::IsPartitioningEnabled()
              ? network_anonymization_key
              : NetworkAnonymizationKey()),
      secure_dns_policy_(secure_dns_policy),
      disable_cert_verification_network_fetches_(
          disable_cert_verification_network_fetches) {
  DCHECK(disable_cert_verification_network_fetches_ ||
         session_usage_ != SessionUsage::kProxy);
  DCHECK(privacy_mode_ == PRIVACY_MODE_DISABLED ||
         session_usage_ != SessionUsage::kProxy);
}

SpdySessionKey::SpdySessionKey(const SpdySessionKey& other) = default;

SpdySessionKey::~SpdySessionKey() = default;

bool SpdySessionKey::operator<(const SpdySessionKey& other) const {
  return std::tie(host_port_pair_, privacy_mode_, proxy_chain_, session_usage_,
                  network_anonymization_key_, secure_dns_policy_,
                  disable_cert_verification_network_fetches_) <
         std::tie(other.host_port_pair_, other.privacy_mode_,
                  other.proxy_chain_, other.session_usage_,
                  other.network_anonymization_key_, other.secure_dns_policy_,
                  other.disable_cert_verification_network_fetches_);
}

bool SpdySessionKey::CanUseForAliasing(const SpdySessionKey& other) const {
  return privacy_mode_ == other.privacy_mode_ &&
         proxy_chain_ == other.proxy_chain_ &&
         session_usage_ == other.session_usage_ &&
         network_anonymization_key_ == other.network_anonymization_key_ &&
         secure_dns_policy_ == other.secure_dns_policy_ &&
         disable_cert_verification_network_fetches_ ==
             other.disable_cert_verification_network_fetches_;
}

std::ostream& operator<<(std::ostream& os, const SpdySessionKey& key) {
  os << "{host_port_pair: " << key.host_port_pair().ToString()
     << ", privacy_mode: " << static_cast<int>(key.privacy_mode())
     << ", proxy_chain: " << key.proxy_chain()
     << ", session_usage: " << static_cast<int>(key.session_usage())
     << ", network_anonymization_key: " << key.network_anonymization_key()
     << ", secure_dns_policy: " << static_cast<int>(key.secure_dns_policy())
     << ", disable_cert_verification_network_fetches: "
     << key.disable_cert_verification_network_fetches() << "}";
  return os;
}

}  // namespace net
