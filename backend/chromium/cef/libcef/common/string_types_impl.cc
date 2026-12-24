// Copyright (c) 2010 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#include <algorithm>
#include <cstring>
#include <string>

#include "base/logging.h"
#include "base/strings/utf_string_conversions.h"
#include "cef/include/internal/cef_string_types.h"

namespace {

void string_utf8_dtor(char* str) {
  delete[] str;
}

void string_utf16_dtor(char16_t* str) {
  delete[] str;
}

}  // namespace

CEF_EXPORT int cef_string_utf16_set(const char16_t* src,
                                    size_t src_len,
                                    cef_string_utf16_t* output,
                                    int copy) {
  cef_string_utf16_clear(output);

  if (copy) {
    if (src && src_len > 0) {
      output->str = new char16_t[src_len + 1];
      if (!output->str) {
        return 0;
      }

      memcpy(output->str, src, src_len * sizeof(char16_t));
      output->str[src_len] = 0;
      output->length = src_len;
      output->dtor = string_utf16_dtor;
    }
  } else {
    output->str = const_cast<char16_t*>(src);
    output->length = src_len;
    output->dtor = nullptr;
  }
  return 1;
}

CEF_EXPORT void cef_string_utf8_clear(cef_string_utf8_t* str) {
  DCHECK(str != nullptr);
  if (str->dtor && str->str) {
    str->dtor(str->str);
  }

  str->str = nullptr;
  str->length = 0;
  str->dtor = nullptr;
}

CEF_EXPORT void cef_string_utf16_clear(cef_string_utf16_t* str) {
  DCHECK(str != nullptr);
  if (str->dtor && str->str) {
    str->dtor(str->str);
  }

  str->str = nullptr;
  str->length = 0;
  str->dtor = nullptr;
}

CEF_EXPORT int cef_string_utf16_cmp(const cef_string_utf16_t* str1,
                                    const cef_string_utf16_t* str2) {
  if (str1->length == 0 && str2->length == 0) {
    return 0;
  }
  int r = std::char_traits<std::u16string::value_type>::compare(
      reinterpret_cast<std::u16string::value_type*>(str1->str),
      reinterpret_cast<std::u16string::value_type*>(str2->str),
      std::min(str1->length, str2->length));
  if (r == 0) {
    if (str1->length > str2->length) {
      return 1;
    } else if (str1->length < str2->length) {
      return -1;
    }
  }
  return r;
}

CEF_EXPORT int cef_string_utf8_to_utf16(const char* src,
                                        size_t src_len,
                                        cef_string_utf16_t* output) {
  std::u16string str;
  bool ret = base::UTF8ToUTF16(src, src_len, &str);
  if (!cef_string_utf16_set(reinterpret_cast<const char16_t*>(str.c_str()),
                            str.length(), output, true)) {
    return false;
  }
  return ret;
}

CEF_EXPORT int cef_string_utf16_to_utf8(const char16_t* src,
                                        size_t src_len,
                                        cef_string_utf8_t* output) {
  std::string str;
  bool ret = base::UTF16ToUTF8(
      reinterpret_cast<const std::u16string::value_type*>(src), src_len, &str);
  cef_string_utf8_clear(output);
  if (!str.empty()) {
    output->str = new char[str.length() + 1];
    memcpy(output->str, str.c_str(), str.length() + 1);
    output->length = str.length();
    output->dtor = string_utf8_dtor;
  }
  return ret;
}

cef_string_userfree_utf16_t cef_string_userfree_utf16_alloc() {
  cef_string_utf16_t* s = new cef_string_utf16_t;
  memset(s, 0, sizeof(cef_string_utf16_t));
  return s;
}

CEF_EXPORT void cef_string_userfree_utf16_free(
    cef_string_userfree_utf16_t str) {
  cef_string_utf16_clear(str);
  delete str;
}
