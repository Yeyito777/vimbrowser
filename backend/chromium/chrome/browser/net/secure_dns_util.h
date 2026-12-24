// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_NET_SECURE_DNS_UTIL_H_
#define CHROME_BROWSER_NET_SECURE_DNS_UTIL_H_

#include <memory>

#include "services/network/public/cpp/network_context_getter.h"

namespace chrome_browser_net {
class DnsProbeRunner;
}  // namespace chrome_browser_net

namespace net {
class DnsOverHttpsConfig;
}  // namespace net

namespace chrome_browser_net::secure_dns {

void UpdateValidationHistogram(bool valid);
void UpdateProbeHistogram(bool success);

// Returns a DNS prober configured for testing DoH servers
std::unique_ptr<DnsProbeRunner> MakeProbeRunner(
    net::DnsOverHttpsConfig doh_config,
    const network::NetworkContextGetter& network_context_getter);

}  // namespace chrome_browser_net::secure_dns

#endif  // CHROME_BROWSER_NET_SECURE_DNS_UTIL_H_
