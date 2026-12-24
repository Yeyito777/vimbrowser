// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_WEBID_FLAGS_H_
#define CONTENT_BROWSER_WEBID_FLAGS_H_

#include <optional>

// Flags to control WebID for testing/debugging.

namespace content::webid {

// Whether sending of SameSite=Lax cookies is enabled.
bool IsSameSiteLaxEnabled();

}  // namespace content::webid

#endif  // CONTENT_BROWSER_WEBID_FLAGS_H_
