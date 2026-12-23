// Copyright 2026 The Vimbrowser Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_NETWORK_PUBLIC_CPP_TRACKER_LIST_H_
#define SERVICES_NETWORK_PUBLIC_CPP_TRACKER_LIST_H_

#include "base/component_export.h"

class GURL;

namespace network {

// Whether `url` belongs to an advertising or analytics host that a tab with
// blocking on should not load. `resource_type` is the value from
// `ResourceRequest::resource_type`. Top-level pages, stylesheets and fonts are
// never blocked.
COMPONENT_EXPORT(NETWORK_CPP)
bool IsTrackerRequest(const GURL& url, int resource_type);

}  // namespace network

#endif  // SERVICES_NETWORK_PUBLIC_CPP_TRACKER_LIST_H_
