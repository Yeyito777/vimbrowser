// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/cookies/cookie_constants.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/metrics/histogram_functions.h"
#include "base/metrics/histogram_macros.h"
#include "base/notreached.h"
#include "base/rand_util.h"
#include "base/strings/string_util.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace net {

const base::TimeDelta kLaxAllowUnsafeMaxAge = base::Minutes(2);
const base::TimeDelta kShortLaxAllowUnsafeMaxAge = base::Seconds(10);

namespace {

const char kPriorityLow[] = "low";
const char kPriorityMedium[] = "medium";
const char kPriorityHigh[] = "high";

const char kSameSiteLax[] = "lax";
const char kSameSiteStrict[] = "strict";
const char kSameSiteNone[] = "none";
const char kSameSiteExtended[] = "extended";
const char kSameSiteUnspecified[] = "unspecified";

}  // namespace

std::string CookiePriorityToString(CookiePriority priority) {
  switch(priority) {
    case COOKIE_PRIORITY_HIGH:
      return kPriorityHigh;
    case COOKIE_PRIORITY_MEDIUM:
      return kPriorityMedium;
    case COOKIE_PRIORITY_LOW:
      return kPriorityLow;
    default:
      NOTREACHED();
  }
}

CookiePriority StringToCookiePriority(const std::string& priority) {
  std::string priority_comp = base::ToLowerASCII(priority);

  if (priority_comp == kPriorityHigh)
    return COOKIE_PRIORITY_HIGH;
  if (priority_comp == kPriorityMedium)
    return COOKIE_PRIORITY_MEDIUM;
  if (priority_comp == kPriorityLow)
    return COOKIE_PRIORITY_LOW;

  return COOKIE_PRIORITY_DEFAULT;
}

std::string CookieSameSiteToString(CookieSameSite same_site) {
  switch (same_site) {
    case CookieSameSite::LAX_MODE:
      return kSameSiteLax;
    case CookieSameSite::STRICT_MODE:
      return kSameSiteStrict;
    case CookieSameSite::NO_RESTRICTION:
      return kSameSiteNone;
    case CookieSameSite::UNSPECIFIED:
      return kSameSiteUnspecified;
  }
}

std::pair<CookieSameSite, CookieSameSiteString> StringToCookieSameSite(
    std::string_view same_site) {
  if (base::EqualsCaseInsensitiveASCII(same_site, kSameSiteNone)) {
    return {CookieSameSite::NO_RESTRICTION, CookieSameSiteString::kNone};
  } else if (base::EqualsCaseInsensitiveASCII(same_site, kSameSiteLax)) {
    return {CookieSameSite::LAX_MODE, CookieSameSiteString::kLax};
  } else if (base::EqualsCaseInsensitiveASCII(same_site, kSameSiteStrict)) {
    return {CookieSameSite::STRICT_MODE, CookieSameSiteString::kStrict};
  } else if (base::EqualsCaseInsensitiveASCII(same_site, kSameSiteExtended)) {
    // Extended isn't supported anymore -- we just parse it for UMA stats.
    return {CookieSameSite::UNSPECIFIED, CookieSameSiteString::kExtended};
  } else if (same_site == "") {
    return {CookieSameSite::UNSPECIFIED, CookieSameSiteString::kEmptyString};
  }
  return {CookieSameSite::UNSPECIFIED, CookieSameSiteString::kUnrecognized};
}

const char kEmptyCookiePartitionKey[] = "";

}  // namespace net
