// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PRELOADING_CHROME_PRELOADING_H_
#define CHROME_BROWSER_PRELOADING_CHROME_PRELOADING_H_

#include "content/public/browser/preloading.h"

// If you change any of the following enums or static variables, please follow
// the process in go/preloading-dashboard-updates to update the mapping
// reflected in dashboard, or if you are not a Googler, please file an FYI bug
// on https://crbug.new with component Internals>Preload.

// Defines various embedder triggering mechanisms which triggers different
// preloading operations mentioned in //content/public/browser/preloading.h.

// These values are persisted to logs. Entries should not be renumbered and
// numeric values should never be reused.
//
// Advance numbering by +1 when adding a new element.
//
// Please make sure Chrome `PreloadingPredictor` are defined after 100
// (inclusive) as 99 and below are reserved for content-public and
// content-internal definitions. Both the value and the name should be unique
// across all the namespaces.
//
// LINT.IfChange
namespace chrome_preloading_predictor {
// When a pointerdown (e.g. mousedown or touchstart) event happens on an
// anchor element with an href value pointing to an HTTP(S) origin, we may
// attempt to preload the link.
inline constexpr content::PreloadingPredictor kPointerDownOnAnchor(
    101,
    "PointerDownOnAnchor");

// IDs 100 and 102-117 are reserved for retired Chrome UI triggers.
}  // namespace chrome_preloading_predictor
// LINT.ThenChange()

// These values are persisted to logs. Entries should not be renumbered and
// numeric values should never be reused.
//
// LINT.IfChange
namespace chrome_preloading_eligibility {
inline constexpr auto kUnableToGetLoadingPredictor =
    content::PreloadingEligibility::kPreloadingEligibilityContentEnd;
static_assert(static_cast<int>(kUnableToGetLoadingPredictor) == 100);
// IDs 101-107 are reserved for retired Chrome UI triggers.
}  // namespace chrome_preloading_eligibility
// LINT.ThenChange()

#endif  // CHROME_BROWSER_PRELOADING_CHROME_PRELOADING_H_
