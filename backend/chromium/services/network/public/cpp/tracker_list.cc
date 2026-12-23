// Copyright 2026 The Vimbrowser Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/network/public/cpp/tracker_list.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "url/gurl.h"

namespace network {

namespace {

// Values of blink::mojom::ResourceType, which `ResourceRequest::resource_type`
// carries as an integer.
constexpr int kMainFrame = 0;
constexpr int kStylesheet = 2;
constexpr int kFontResource = 5;

}  // namespace

bool IsTrackerRequest(const GURL& url, int resource_type) {
  if (resource_type == kMainFrame || resource_type == kStylesheet ||
      resource_type == kFontResource) {
    return false;
  }

  // GURL already parsed and canonicalized the authority. Never scan the
  // path, query, credentials or port, or transcode the URL to UTF-16.
  std::string_view host = url.host();
  while (host.ends_with('.')) {
    host.remove_suffix(1);
  }
  if (host.empty()) {
    return false;
  }

  // Check labels from the full host down to its parents. Keep the default
  // list limited to advertising, auctions and analytics.
  static constexpr std::string_view kBlockedDomains[] = {
      "2mdn.net",
      "3lift.com",
      "ad-delivery.net",
      "adnxs.com",
      "adservice.google.com",
      "adservice.google.com.pa",
      "adsrvr.org",
      "amazon-adsystem.com",
      "analytics.yahoo.com",
      "btloader.com",
      "ccgateway.net",
      "criteo.com",
      "crwdcntrl.net",
      "dns-finder.com",
      "doubleclick.net",
      "everesttech.net",
      "eyeota.net",
      "fixedfold.com",
      "google-analytics.com",
      "googlesyndication.com",
      "googletagmanager.com",
      "id5-sync.com",
      "intergi.com",
      "intergient.com",
      "lijit.com",
      "pubmatic.com",
      "rubiconproject.com",
      "scorecardresearch.com",
      "tapad.com",
  };
  static_assert(std::ranges::is_sorted(kBlockedDomains));
  for (;;) {
    if (std::ranges::binary_search(kBlockedDomains, host)) {
      return true;
    }
    const size_t dot = host.find('.');
    if (dot == std::string_view::npos) {
      return false;
    }
    host.remove_prefix(dot + 1);
  }
}

}  // namespace network
