// Copyright (c) 2011 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#include "cef/libcef/common/net/http_header_utils.h"

#include <algorithm>

#include "base/strings/string_util.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"

using net::HttpResponseHeaders;

namespace HttpHeaderUtils {

std::string GenerateHeaders(const HeaderMap& map) {
  std::string headers;

  for (const auto& [key, value] : map) {
    if (!key.empty()) {
      // Delimit with "\r\n".
      if (!headers.empty()) {
        headers += "\r\n";
      }

      headers += std::string(key) + ": " + std::string(value);
    }
  }

  return headers;
}

void MakeASCIILower(std::string* str) {
  std::transform(str->begin(), str->end(), str->begin(), ::tolower);
}
}  // namespace HttpHeaderUtils
