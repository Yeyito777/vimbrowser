// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef NET_DNS_PUBLIC_DOH_PROVIDER_ENTRY_H_
#define NET_DNS_PUBLIC_DOH_PROVIDER_ENTRY_H_

#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/flat_set.h"
#include "base/feature_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/raw_ref.h"
#include "net/base/ip_address.h"
#include "net/base/net_export.h"
#include "net/dns/public/dns_over_https_server_config.h"

namespace net {

// Represents insecure DNS and DoH services run by the same provider. These
// entries are used to support upgrade from insecure DNS services to associated
// DoH services in automatic mode.
//
// To be eligible for auto-upgrade, an entry must have a non-empty
// `dns_over_53_server_ip_strs`.
// DohProviderEntries are only constructed with static data in production.
struct NET_EXPORT DohProviderEntry {
 public:
  using List = std::vector<raw_ptr<const DohProviderEntry, VectorExperimental>>;

  std::string_view provider;
  std::set<IPAddress> ip_addresses;
  DnsOverHttpsServerConfig doh_server_config;

  // Returns the full list of DoH providers. A subset of this list may be used
  // to support upgrade in automatic mode.
  static const List& GetList();

  // Entries are neither copyable nor moveable. This allows tests to construct a
  // List but ensures that `const DohProviderEntry*` is a safe type for
  // application code.
  DohProviderEntry(DohProviderEntry& other) = delete;
  DohProviderEntry(DohProviderEntry&& other);

  ~DohProviderEntry();

 private:
  // DohProviderEntry must be constructed with strings with static storage
  // duration that are never destroyed.
  DohProviderEntry(
      std::string_view provider,
      std::initializer_list<std::string_view> dns_over_53_server_ip_strs,
      std::string dns_over_https_template,
      std::initializer_list<std::string_view> dns_over_https_server_ip_strs =
          {});
};

}  // namespace net

#endif  // NET_DNS_PUBLIC_DOH_PROVIDER_ENTRY_H_
