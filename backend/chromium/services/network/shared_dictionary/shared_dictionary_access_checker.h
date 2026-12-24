// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_NETWORK_SHARED_DICTIONARY_SHARED_DICTIONARY_ACCESS_CHECKER_H_
#define SERVICES_NETWORK_SHARED_DICTIONARY_SHARED_DICTIONARY_ACCESS_CHECKER_H_

#include "base/component_export.h"
#include "base/memory/raw_ref.h"
#include "base/types/optional_ref.h"
#include "net/cookies/cookie_partition_key.h"

class GURL;

namespace net {
class IsolationInfo;
class SiteForCookies;
}  // namespace net

namespace network {

class NetworkContext;

// Determines whether a network transaction is allowed to use a shared
// dictionary.
class COMPONENT_EXPORT(NETWORK_SERVICE) SharedDictionaryAccessChecker final {
 public:
  explicit SharedDictionaryAccessChecker(NetworkContext& context);
  ~SharedDictionaryAccessChecker();

  SharedDictionaryAccessChecker(const SharedDictionaryAccessChecker&) = delete;
  SharedDictionaryAccessChecker& operator=(
      const SharedDictionaryAccessChecker&) = delete;

  bool CheckAllowedToWrite(const GURL& dictionary_url,
                           const net::SiteForCookies& site_for_cookies,
                           const net::IsolationInfo& isolation_info);
  bool CheckAllowedToRead(
      const GURL& target_resource_url,
      const net::SiteForCookies& site_for_cookies,
      const net::IsolationInfo& isolation_info,
      base::optional_ref<const net::CookiePartitionKey> cookie_partition_key);

 private:
  const raw_ref<NetworkContext> context_;
};

}  // namespace network

#endif  // SERVICES_NETWORK_SHARED_DICTIONARY_SHARED_DICTIONARY_ACCESS_CHECKER_H_
