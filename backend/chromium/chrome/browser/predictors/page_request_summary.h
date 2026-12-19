// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PREDICTORS_PAGE_REQUEST_SUMMARY_H_
#define CHROME_BROWSER_PREDICTORS_PAGE_REQUEST_SUMMARY_H_

#include <map>
#include <string>

#include "services/network/public/mojom/fetch_api.mojom-forward.h"
#include "third_party/blink/public/mojom/loader/resource_load_info.mojom-forward.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace predictors {

// Data collected for origin-based prediction, for a single origin during a
// page load (see PageRequestSummary).
struct OriginRequestSummary {
  OriginRequestSummary();
  OriginRequestSummary(const OriginRequestSummary& other);
  ~OriginRequestSummary();

  url::Origin origin;
  bool always_access_network = false;
  bool accessed_network = false;
  int first_occurrence = 0;
};

// Stores the data learned from a single navigation.
struct PageRequestSummary {
  PageRequestSummary(const GURL& initial_url, const GURL& main_frame_url);
  void UpdateOrAddResource(const blink::mojom::ResourceLoadInfo& resource);

  GURL initial_url;
  GURL main_frame_url;
  std::map<url::Origin, OriginRequestSummary> origins;

 private:
  static bool IsHandledResourceType(
      network::mojom::RequestDestination destination,
      const std::string& mime_type);
  void RecordOrigin(const url::Origin& origin,
                    const blink::mojom::CommonNetworkInfoPtr& network_info);
};

}  // namespace predictors

#endif  // CHROME_BROWSER_PREDICTORS_PAGE_REQUEST_SUMMARY_H_
