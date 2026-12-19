// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_PUBLIC_BROWSER_HISTOGRAM_FETCHER_H_
#define CONTENT_PUBLIC_BROWSER_HISTOGRAM_FETCHER_H_

#include "base/callback_list.h"
#include "build/build_config.h"
#include "content/common/content_export.h"

namespace content {

#if BUILDFLAG(IS_MAC)
// App shims run outside Content's child-process registry. A connected shim
// can contribute local deltas when the user requests child histograms.
CONTENT_EXPORT base::CallbackListSubscription RegisterAppShimHistogramFetcher(
    base::RepeatingClosure fetch);
#endif

}  // namespace content

#endif  // CONTENT_PUBLIC_BROWSER_HISTOGRAM_FETCHER_H_
