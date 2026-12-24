// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_PUBLIC_BROWSER_BTM_REDIRECT_H_
#define CONTENT_PUBLIC_BROWSER_BTM_REDIRECT_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/functional/callback_forward.h"
#include "base/time/time.h"
#include "content/common/content_export.h"
#include "url/gurl.h"

namespace content {

enum class BtmCookieMode { kBlock3PC, kOffTheRecord_Block3PC };

enum class BtmRedirectType { kClient, kServer };

// BtmDataAccessType:
// NOTE: We use this type as a bitfield and emit it in metrics as the
// CookieAccessType enum. Don't change the values or add additional members.
enum class BtmDataAccessType {
  kUnknown = -1,
  kNone = 0,
  kRead = 1,
  kWrite = 2,
  kReadWrite = 3
};

// Properties of a redirect chain common to all the URLs within the chain.
struct CONTENT_EXPORT BtmRedirectChain {
 public:
  BtmRedirectChain(const GURL& initial_url,
                   const GURL& final_url,
                   size_t length,
                   bool is_partial_chain,
                   bool are_3pcs_generally_enabled);
  BtmRedirectChain(const BtmRedirectChain&);
  ~BtmRedirectChain();

  const GURL initial_url;
  // The eTLD+1 of initial_url, cached.
  const std::string initial_site;

  const GURL final_url;
  // The eTLD+1 of final_url, cached.
  const std::string final_site;

  // initial_site == final_site, cached.
  const bool initial_and_final_sites_same;
  const size_t length;
  // True if the chain is missing the end URL. This occurs when redirects are
  // trimmed from the front of the in-progress redirect chain.
  const bool is_partial_chain;
  const bool are_3pcs_generally_enabled;

  // These properties aren't known at the time of creation, and are filled in
  // later:
  std::optional<BtmCookieMode> cookie_mode;
};

// Properties of one URL within a redirect chain.
struct CONTENT_EXPORT BtmRedirect {
 public:
  static std::unique_ptr<BtmRedirect> CreateForServer(
      const GURL& redirector_url,
      BtmDataAccessType access_type,
      base::Time time,
      bool was_response_cached,
      int response_code,
      base::TimeDelta server_bounce_delay);

  static std::unique_ptr<BtmRedirect> CreateForClient(
      const GURL& redirector_url,
      BtmDataAccessType access_type,
      base::Time time,
      bool has_sticky_activation,
      bool web_authn_assertion_request_succeeded);

  BtmRedirect(const BtmRedirect&);
  ~BtmRedirect();

  // These properties are required for all redirects:

  // Corresponds to the URL that triggers the redirection. In the case of
  // server redirects, the URL that received a redirect status code e.g. 301. In
  // the case of a client redirect, the URL of the page that initiated the
  // navigation e.g. called `window.location.href = "https://foo.example";`
  const GURL redirector_url;
  const std::string site;  // The cached result of GetSiteForBtm(url).
  const BtmRedirectType redirect_type;
  BtmDataAccessType
      access_type;  // May be updated by late cookie notifications.
  const base::Time time;

  // These properties aren't known at the time of creation, and are filled in
  // later:
  std::optional<bool> site_had_user_activation;
  std::optional<bool> site_had_webauthn_assertion;
  std::optional<bool> has_3pc_exception;

  // The following properties are only applicable for client-side redirects:

  // For client redirects, whether the user ever interacted with the page during
  // this navigation.
  const bool has_sticky_activation;
  // For client redirects, whether the user ever triggered a web authn assertion
  // call.
  const bool web_authn_assertion_request_succeeded;

  // The following properties are only applicable for server-side redirects:
  const bool was_response_cached;
  const int response_code;
  const base::TimeDelta server_bounce_delay;

 private:
  BtmRedirect(const GURL& redirector_url,
              BtmRedirectType redirect_type,
              BtmDataAccessType access_type,
              base::Time time,
              bool has_sticky_activation,
              bool web_authn_assertion_request_succeeded,
              bool was_response_cached,
              int response_code,
              base::TimeDelta server_bounce_delay);
};

// a movable BtmRedirect, essentially
using BtmRedirectPtr = std::unique_ptr<BtmRedirect>;

// a movable BtmRedirectChain, essentially
using BtmRedirectChainPtr = std::unique_ptr<BtmRedirectChain>;

}  // namespace content

#endif  // CONTENT_PUBLIC_BROWSER_BTM_REDIRECT_H_
