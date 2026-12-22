// Copyright 2026 The Vimbrowser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef NET_URL_REQUEST_COMPUTE_REFERRER_H_
#define NET_URL_REQUEST_COMPUTE_REFERRER_H_

#include "net/base/net_export.h"
#include "net/url_request/referrer_policy.h"
#include "url/gurl.h"

namespace net {

// Apply the request's referrer policy before a request or redirect. Callers
// that record origin metrics may reuse the same origin comparison.
NET_EXPORT GURL ComputeReferrerForPolicy(
    ReferrerPolicy policy,
    const GURL& original_referrer,
    const GURL& destination,
    bool* same_origin_out_for_metrics = nullptr);

}  // namespace net

#endif  // NET_URL_REQUEST_COMPUTE_REFERRER_H_
