// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/url_formatter/elide_url.h"

#include <stddef.h>

#include <string_view>

#include "base/check_op.h"
#include "base/i18n/rtl.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "build/robolectric_buildflags.h"
#include "components/url_formatter/url_formatter.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_ROBOLECTRIC)
#include "ui/gfx/text_constants.h"  // nogncheck
#include "ui/gfx/text_elider.h"     // nogncheck
#include "ui/gfx/text_utils.h"      // nogncheck
#endif

namespace {

#if !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_ROBOLECTRIC)
const char16_t kDot = '.';

#endif  // !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_ROBOLECTRIC)

bool ShouldShowScheme(std::string_view scheme,
                      const url_formatter::SchemeDisplay scheme_display) {
  switch (scheme_display) {
    case url_formatter::SchemeDisplay::SHOW:
      return true;

    case url_formatter::SchemeDisplay::OMIT_HTTP_AND_HTTPS:
      return scheme != url::kHttpsScheme && scheme != url::kHttpScheme;

    case url_formatter::SchemeDisplay::OMIT_CRYPTOGRAPHIC:
      return scheme != url::kHttpsScheme && scheme != url::kWssScheme;
  }

  return true;
}

// TODO(jshin): Come up with a way to show Bidi URLs 'safely' (e.g. wrap up
// the entire url with {LSI, PDI} and individual domain labels with {FSI, PDI}).
// See http://crbug.com/650760 . For now, fall back to punycode if there's a
// strong RTL character.
std::u16string HostForDisplay(std::string_view host_in_puny) {
  std::u16string host = url_formatter::IDNToUnicode(host_in_puny);
  return base::i18n::StringContainsStrongRTLChars(host)
             ? base::ASCIIToUTF16(host_in_puny)
             : host;
}

}  // namespace

namespace url_formatter {

std::u16string FormatUrlForSecurityDisplay(const GURL& url,
                                           const SchemeDisplay scheme_display) {
  if (!url.is_valid() || url.is_empty() || !url.IsStandard()) {
    return url_formatter::FormatUrl(url);
  }

  constexpr std::u16string_view colon(u":");

  if (url.SchemeIsFile()) {
    return base::StrCat({url::kFileScheme16, url::kStandardSchemeSeparator16,
                         base::UTF8ToUTF16(url.GetPath())});
  }

  if (url.SchemeIsFileSystem()) {
    const GURL* inner_url = url.inner_url();
    if (inner_url->SchemeIsFile()) {
      return base::StrCat({url::kFileSystemScheme16, colon,
                           FormatUrlForSecurityDisplay(*inner_url),
                           base::UTF8ToUTF16(url.GetPath())});
    }
    return base::StrCat({url::kFileSystemScheme16, colon,
                         FormatUrlForSecurityDisplay(*inner_url)});
  }

  const GURL origin = url.DeprecatedGetOriginAsURL();
  std::string_view scheme = origin.scheme();
  std::string_view host = origin.host();

  std::u16string result;
  if (ShouldShowScheme(scheme, scheme_display)) {
    result = base::StrCat(
        {base::UTF8ToUTF16(scheme), url::kStandardSchemeSeparator16});
  }
  result += HostForDisplay(host);

  const int port = origin.IntPort();
  const int default_port = url::DefaultPortForScheme(scheme);
  if (port != url::PORT_UNSPECIFIED && port != default_port) {
    result += base::StrCat({colon, base::UTF8ToUTF16(origin.port())});
  }

  return result;
}

std::u16string FormatOriginForSecurityDisplay(
    const url::Origin& origin,
    const SchemeDisplay scheme_display) {
  std::string_view scheme = origin.scheme();
  std::string_view host = origin.host();
  if (scheme.empty() && host.empty()) {
    return std::u16string();
  }

  constexpr std::u16string_view colon(u":");

  std::u16string result;
  if (ShouldShowScheme(scheme, scheme_display)) {
    result = base::StrCat(
        {base::UTF8ToUTF16(scheme), url::kStandardSchemeSeparator16});
  }
  result += HostForDisplay(host);

  int port = static_cast<int>(origin.port());
  const int default_port = url::DefaultPortForScheme(scheme);
  if (port != 0 && port != default_port) {
    result += base::StrCat({colon, base::NumberToString16(origin.port())});
  }

  return result;
}

std::u16string FormatUrlForDisplayOmitSchemePathAndTrivialSubdomains(
    const GURL& url) {
  return url_formatter::FormatUrl(
      url,
      url_formatter::kFormatUrlOmitDefaults |
          url_formatter::kFormatUrlTrimAfterHost |
          url_formatter::kFormatUrlOmitHTTPS |
          url_formatter::kFormatUrlOmitTrivialSubdomains,
      base::UnescapeRule::SPACES, nullptr, nullptr, nullptr);
}

}  // namespace url_formatter
