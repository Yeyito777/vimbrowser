// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/network/public/cpp/features.h"

#include "base/feature_list.h"
#include "base/metrics/field_trial_params.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/system/sys_info.h"
#include "build/build_config.h"
#include "net/base/mime_sniffer.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace network::features {

// https://fetch.spec.whatwg.org/#cors-non-wildcard-request-header-name
BASE_FEATURE(kCorsNonWildcardRequestHeadersSupport,
             base::FEATURE_DISABLED_BY_DEFAULT);

// Do not send TLS client certificates in CORS preflight. Omit all client certs
// and continue the handshake without sending one if requested.
BASE_FEATURE(kOmitCorsClientCert, base::FEATURE_DISABLED_BY_DEFAULT);

// Enables Local Network Access checks for WebRTC.
// Blocks local network requests without user permission to prevent exploitation
// of vulnerable local devices.
//
// Spec: https://wicg.github.io/local-network-access/
BASE_FEATURE(kLocalNetworkAccessChecksWebRTC,
             base::FEATURE_DISABLED_BY_DEFAULT);

// If true, local network access checks will only apply for loopback addresses.
BASE_FEATURE_PARAM(bool,
                   kLocalNetworkAccessChecksWebRTCLoopbackOnly,
                   &kLocalNetworkAccessChecksWebRTC,
                   /*name=*/"LocalNetworkAccessChecksWebRTCLoopbackOnly",
                   /*default_value=*/false);

// Splits the Local Network Access permission into 2 permissions. See
// crbug.com/465491626.
BASE_FEATURE(kLocalNetworkAccessChecksSplitPermissions,
             base::FEATURE_ENABLED_BY_DEFAULT);

// Enable the shared storage API. Note that enabling this feature does not
// automatically expose this API to the web, it only allows the element to be
// enabled by the runtime enabled feature, for origin trials.
// https://github.com/pythagoraskitty/shared-storage/blob/main/README.md
// vimbrowser: Privacy Sandbox web APIs are removed.
BASE_FEATURE(kSharedStorageAPI, base::FEATURE_DISABLED_BY_DEFAULT);

// Kill switch for the Interest Group API, i.e. if disabled, the
// API exposure will be disabled regardless of the OT config.
// vimbrowser: Privacy Sandbox web APIs are removed.
BASE_FEATURE(kInterestGroupStorage, base::FEATURE_DISABLED_BY_DEFAULT);

BASE_FEATURE(kCSPScriptSrcHashesInV1,
             "ScriptSrcHashesV1",
             base::FEATURE_ENABLED_BY_DEFAULT);

}  // namespace network::features
