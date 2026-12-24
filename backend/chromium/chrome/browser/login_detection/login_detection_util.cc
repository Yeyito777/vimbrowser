// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/login_detection/login_detection_util.h"

#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/scheme_host_port.h"
#include "url/url_canon.h"

namespace login_detection {

BASE_FEATURE(kLoginDetection,
             base::FEATURE_ENABLED_BY_DEFAULT
);

std::string GetSiteNameForURL(const GURL& url) {
  DCHECK(url.SchemeIsHTTPOrHTTPS());
  std::string domain = net::registry_controlled_domains::GetDomainAndRegistry(
      url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  std::string scheme = url.GetScheme();
  // Use the default port for the scheme to ignore any non-standard ports for
  // the scheme from the final string being returned. So,
  // https://www.foo.com:1000/page.html would return just https://foo.com
  return url::SchemeHostPort(scheme, domain.empty() ? url.GetHost() : domain,
                             url::DefaultPortForScheme(scheme))
      .Serialize();
}

std::set<std::string> GetOAuthLoginStartQueryParams() {
  return {"client_id"};
}

std::set<std::string> GetOAuthLoginCompleteQueryParams() {
  return {"code", "access_token", "id_token"};
}

size_t GetOAuthLoginFlowStartToCompleteLimit() {
  // By default allow 4 navigations (including the OAuth start navigation)
  // before an OAuth completion is detected. This allows some leeway for the
  // user to type-in password and login to the OAuth provider.
  return 4;
}

size_t GetOauthLoggedInSitesMaxSize() {
  return 100;
}

}  // namespace login_detection
