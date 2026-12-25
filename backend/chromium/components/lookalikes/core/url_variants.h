// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_LOOKALIKES_CORE_URL_VARIANTS_H_
#define COMPONENTS_LOOKALIKES_CORE_URL_VARIANTS_H_

#include <string>
#include <vector>

class GURL;

namespace lookalikes {

// Canonicalizes url as per Google Safe Browsing Specification.
// See: https://developers.google.com/safe-browsing/v4/urls-hashing
void CanonicalizeUrl(const GURL& url,
                     std::string* canonicalized_hostname,
                     std::string* canonicalized_path,
                     std::string* canonicalized_query);

// Returns the host suffix combinations from the hostname in the URL, as
// described there.
void GenerateHostVariantsToCheck(const std::string& host,
                                 std::vector<std::string>* hosts);

// Returns the path prefix combinations from the path in the URL, as described
// there.
void GeneratePathVariantsToCheck(const std::string& path,
                                 const std::string& query,
                                 std::vector<std::string>* paths);

}  // namespace lookalikes

#endif  // COMPONENTS_LOOKALIKES_CORE_URL_VARIANTS_H_
