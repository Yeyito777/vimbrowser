// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/dom_distiller/core/url_utils.h"

#include <string>
#include <string_view>

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/uuid.h"
#include "components/dom_distiller/core/url_constants.h"
#include "crypto/sha2.h"
#include "net/base/url_util.h"
#include "url/gurl.h"
#include "url/url_util.h"

namespace dom_distiller {

namespace url_utils {

namespace {

const char kSeparator[] = "_";

std::string SHA256InHex(std::string_view str) {
  std::string sha256 = crypto::SHA256HashString(str);
  return base::HexEncodeLower(sha256);
}

}  // namespace

GURL GetOriginalUrlFromDistillerUrl(const GURL& url) {
  if (!IsUrlDistilledFormat(url))
    return url;

  std::string original_url_str;
  net::GetValueForKeyInQuery(url, kUrlKey, &original_url_str);

  // Make sure kDomDistillerScheme is considered standard scheme for
  // |GURL::host()| to work correctly.
  DCHECK(url::IsStandard(kDomDistillerScheme));
  std::vector<std::string_view> pieces = base::SplitStringPiece(
      url.host(), kSeparator, base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);
  if (pieces.size() != 2)
    return GURL();
  if (SHA256InHex(original_url_str) != pieces[1])
    return GURL();
  const GURL original_url(original_url_str);
  if (!IsUrlDistillable(original_url))
    return GURL();

  return original_url;
}

bool IsUrlDistillable(const GURL& url) {
  return url.is_valid() && url.SchemeIsHTTPOrHTTPS();
}

bool IsUrlDistilledFormat(const GURL& url) {
  return url.is_valid() && url.GetScheme() == kDomDistillerScheme;
}

}  // namespace url_utils

}  // namespace dom_distiller
