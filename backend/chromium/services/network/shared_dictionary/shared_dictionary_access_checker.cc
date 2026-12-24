// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/network/shared_dictionary/shared_dictionary_access_checker.h"

#include "net/base/isolation_info.h"
#include "net/shared_dictionary/shared_dictionary_isolation_key.h"
#include "services/network/cookie_manager.h"
#include "services/network/cookie_settings.h"
#include "services/network/network_context.h"

namespace network {

SharedDictionaryAccessChecker::SharedDictionaryAccessChecker(
    NetworkContext& context)
    : context_(context) {}

SharedDictionaryAccessChecker::~SharedDictionaryAccessChecker() = default;

bool SharedDictionaryAccessChecker::CheckAllowedToWrite(
    const GURL& dictionary_url,
    const net::SiteForCookies& site_for_cookies,
    const net::IsolationInfo& isolation_info) {
  std::optional<net::CookiePartitionKey> cookie_partition_key =
      net::CookiePartitionKey::FromNetworkIsolationKey(
          isolation_info.network_isolation_key(),
          isolation_info.site_for_cookies(), net::SchemefulSite(dictionary_url),
          isolation_info.IsMainFrameRequest());

  return CheckAllowedToRead(dictionary_url, site_for_cookies, isolation_info,
                            cookie_partition_key);
}

bool SharedDictionaryAccessChecker::CheckAllowedToRead(
    const GURL& target_resource_url,
    const net::SiteForCookies& site_for_cookies,
    const net::IsolationInfo& isolation_info,
    base::optional_ref<const net::CookiePartitionKey> cookie_partition_key) {
  CHECK(net::SharedDictionaryIsolationKey::MaybeCreate(isolation_info));
  return context_->cookie_manager()
      ->cookie_settings()
      .IsFullCookieAccessAllowed(
          target_resource_url, site_for_cookies,
          isolation_info.top_frame_origin(), net::CookieSettingOverrides(),
          cookie_partition_key);
}

}  // namespace network
