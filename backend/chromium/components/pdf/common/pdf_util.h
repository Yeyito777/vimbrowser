// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PDF_COMMON_PDF_UTIL_H_
#define COMPONENTS_PDF_COMMON_PDF_UTIL_H_

#include "base/containers/span.h"
#include "third_party/skia/include/core/SkColor.h"
#include "url/origin.h"

// Returns whether `origin` is for the built-in PDF extension.
bool IsPdfExtensionOrigin(const url::Origin& origin);

// Returns `true` if the origin is allowed to create the internal PDF plugin.
// Note that for the Pepper-free plugin, this applies to the origin of the
// parent of the frame that contains the in-process plugin.
bool IsPdfInternalPluginAllowedOrigin(
    const url::Origin& origin,
    base::span<const url::Origin> additional_allowed_origins);

// Returns the background color of the PDF extension.
SkColor GetPdfBackgroundColor();

#endif  // COMPONENTS_PDF_COMMON_PDF_UTIL_H_
