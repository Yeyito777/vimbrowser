// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_LOOKALIKES_CORE_LOOKALIKE_URL_UI_UTIL_H_
#define COMPONENTS_LOOKALIKES_CORE_LOOKALIKE_URL_UI_UTIL_H_

#include "components/lookalikes/core/lookalike_url_util.h"

namespace base {
class DictValue;
}  // namespace base

namespace lookalikes {

// Populates |load_time_data| for interstitial HTML.
void PopulateLookalikeUrlBlockingPageStrings(base::DictValue& load_time_data,
                                             const GURL& safe_url,
                                             const GURL& request_url);

// Values added to get shared interstitial HTML to play nice.
void PopulateStringsForSharedHTML(base::DictValue& load_time_data);

}  // namespace lookalikes

#endif  // COMPONENTS_LOOKALIKES_CORE_LOOKALIKE_URL_UI_UTIL_H_
