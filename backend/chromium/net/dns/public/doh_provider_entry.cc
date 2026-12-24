// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/dns/public/doh_provider_entry.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/containers/to_vector.h"
#include "base/no_destructor.h"
#include "net/dns/public/dns_over_https_server_config.h"
#include "net/dns/public/util.h"

namespace net {

namespace {

std::set<IPAddress> ParseIPs(
    const std::initializer_list<std::string_view>& ip_strs) {
  std::set<IPAddress> ip_addresses;
  for (std::string_view ip_str : ip_strs) {
    IPAddress ip_address;
    bool success = ip_address.AssignFromIPLiteral(ip_str);
    DCHECK(success);
    ip_addresses.insert(std::move(ip_address));
  }
  return ip_addresses;
}

DnsOverHttpsServerConfig ParseValidDohTemplate(
    std::string server_template,
    const std::initializer_list<std::string_view>& endpoint_ip_strs) {
  std::set<IPAddress> endpoint_ips = ParseIPs(endpoint_ip_strs);

  std::vector<std::vector<IPAddress>> endpoints;

  // Note: `DnsOverHttpsServerConfig` supports separate groups of endpoint IPs,
  // but for now we'll just support all endpoint IPs combined into one grouping
  // since the only use of the endpoint IPs in the server config combines them
  // anyway.
  if (!endpoint_ips.empty()) {
    endpoints.emplace_back(endpoint_ips.begin(), endpoint_ips.end());
  }

  auto parsed_template = DnsOverHttpsServerConfig::FromString(
      std::move(server_template), std::move(endpoints));
  DCHECK(parsed_template.has_value());  // Template must be valid.
  return std::move(*parsed_template);
}

}  // namespace

// static
const DohProviderEntry::List& DohProviderEntry::GetList() {
  // See /net/docs/adding_doh_providers.md for instructions on modifying this
  // DoH provider list.
  //
  // The provider names in these entries should be kept in sync with the
  // DohProviderId variant list in
  // tools/metrics/histograms/metadata/net/histograms.xml.
  //
  // LINT.IfChange(DohProviderId)
  static const auto entries(base::NoDestructor(std::to_array<DohProviderEntry>(
      {
       {"CleanBrowsingAdult",
        {"185.228.168.10", "185.228.169.11", "2a0d:2a00:1::1", "2a0d:2a00:2::1"},
        "https://doh.cleanbrowsing.org/doh/adult-filter{?dns}"},
       {"CleanBrowsingFamily",
        {"185.228.168.168", "185.228.169.168", "2a0d:2a00:1::", "2a0d:2a00:2::"},
        "https://doh.cleanbrowsing.org/doh/family-filter{?dns}"},
       {"CleanBrowsingSecure",
        {"185.228.168.9", "185.228.169.9", "2a0d:2a00:1::2", "2a0d:2a00:2::2"},
        "https://doh.cleanbrowsing.org/doh/security-filter{?dns}"},
       {"Cloudflare",
        {"1.1.1.1", "1.0.0.1", "2606:4700:4700::1111", "2606:4700:4700::1001"},
        "https://chrome.cloudflare-dns.com/dns-query"},
       {"Comcast",
        {"75.75.75.75", "75.75.76.76", "2001:558:feed::1", "2001:558:feed::2"},
        "https://doh.xfinity.com/dns-query{?dns}"},
       {"Cox",
        {"68.105.28.11", "68.105.28.12", "2001:578:3f::30"},
        "https://doh.cox.net/dns-query"},
       {"Cznic",
        {"185.43.135.1", "193.17.47.1", "2001:148f:fffe::1", "2001:148f:ffff::1"},
        "https://odvr.nic.cz/doh"},
       {"DNS4EU",
        {},
        "https://protective.joindns4.eu/dns-query{?dns}",
        /*dns_over_https_server_ip_strs=*/
        {"86.54.11.1", "86.54.11.201", "2a13:1001::86:54:11:1", "2a13:1001::86:54:11:201"}},
       {"Dnssb",
        {"185.222.222.222", "45.11.45.11", "2a09::", "2a11::"},
        "https://doh.dns.sb/dns-query{?dns}"},
       {"Google",
        {"8.8.8.8", "8.8.4.4", "2001:4860:4860::8888", "2001:4860:4860::8844"},
        "https://dns.google/dns-query{?dns}"},
       {"GoogleDns64",
        {"2001:4860:4860::64", "2001:4860:4860::6464"},
        "https://dns64.dns.google/dns-query{?dns}"},
       {"Iij",
        {},
        "https://public.dns.iij.jp/dns-query"},
       {"Levonet",
        {"109.236.119.2", "109.236.120.2", "2a02:6ca3:0:1::2", "2a02:6ca3:0:2::2"},
        "https://dns.levonet.sk/dns-query{?dns}",
        /*dns_over_https_server_ip_strs=*/
        {"109.236.119.2", "109.236.120.2", "2a02:6ca3:0:1::2", "2a02:6ca3:0:2::2"}},
       {"NextDns",
        {},
        "https://chromium.dns.nextdns.io"},
       {"OpenDNS",
        {"208.67.222.222", "208.67.220.220", "2620:119:35::35", "2620:119:53::53"},
        "https://doh.opendns.com/dns-query{?dns}"},
       {"OpenDNSFamily",
        {"208.67.222.123", "208.67.220.123", "2620:119:35::123", "2620:119:53::123"},
        "https://doh.familyshield.opendns.com/dns-query{?dns}"},
       {"Quad9Cdn",
        {"9.9.9.11", "149.112.112.11", "2620:fe::11", "2620:fe::fe:11"},
        "https://dns11.quad9.net/dns-query"},
       {"Quad9Insecure",
        {"9.9.9.10", "149.112.112.10", "2620:fe::10", "2620:fe::fe:10"},
        "https://dns10.quad9.net/dns-query"},
       {"Quickline",
        {"212.60.61.246", "212.60.63.246", "2001:1a88:10:ffff::1", "2001:1a88:10:ffff::2"},
        "https://doh.quickline.ch/dns-query{?dns}"},
       {"Spectrum1",
        {"209.18.47.61", "209.18.47.62", "2001:1998:0f00:0001::1", "2001:1998:0f00:0002::1"},
        "https://doh-01.spectrum.com/dns-query{?dns}"},
       {"Spectrum2",
        {"209.18.47.61", "209.18.47.62", "2001:1998:0f00:0001::1", "2001:1998:0f00:0002::1"},
        "https://doh-02.spectrum.com/dns-query{?dns}"},
      })));
  // LINT.ThenChange(//tools/metrics/histograms/metadata/net/histograms.xml:DohProviderId)

  static const base::NoDestructor<DohProviderEntry::List> providers(
      base::ToVector(*entries, [](const DohProviderEntry& entry) {
        return raw_ptr<const DohProviderEntry, VectorExperimental>(&entry);
      }));
  return *providers;
}

DohProviderEntry::~DohProviderEntry() = default;

DohProviderEntry::DohProviderEntry(
    std::string_view provider,
    std::initializer_list<std::string_view> dns_over_53_server_ip_strs,
    std::string dns_over_https_template,
    std::initializer_list<std::string_view> dns_over_https_server_ip_strs)
    : provider(provider),
      ip_addresses(ParseIPs(dns_over_53_server_ip_strs)),
      doh_server_config(
          ParseValidDohTemplate(std::move(dns_over_https_template),
                                dns_over_https_server_ip_strs)) {}

DohProviderEntry::DohProviderEntry(DohProviderEntry&& other) = default;
}  // namespace net
