// Copyright (c) 2019 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_NET_SERVICE_COOKIE_HELPER_H_
#define CEF_LIBCEF_BROWSER_NET_SERVICE_COOKIE_HELPER_H_

#include "base/functional/callback_forward.h"
#include "cef/libcef/browser/browser_context.h"
#include "net/cookies/canonical_cookie.h"

namespace network {
struct ResourceRequest;
}  // namespace network

namespace net_service::cookie_helper {

// Returns true if the scheme for |url| supports cookies. |cookieable_schemes|
// is the optional list of schemes that the client has explicitly registered as
// cookieable, which may intentionally exclude standard schemes.
bool IsCookieableScheme(
    const GURL& url,
    const std::optional<std::vector<std::string>>& cookieable_schemes);

// Load the cookies that the browser would send with |request|. They will not be
// set on |request|; that should be done in |callback|. Must be called on the IO
// thread.
using LoadCookiesCallback =
    base::OnceCallback<void(const net::CookieAccessResultList& cookies)>;
void LoadCookies(const CefBrowserContext::Getter& browser_context_getter,
                 const network::ResourceRequest& request,
                 LoadCookiesCallback callback);

}  // namespace net_service::cookie_helper

#endif  // CEF_LIBCEF_BROWSER_NET_SERVICE_COOKIE_HELPER_H_
