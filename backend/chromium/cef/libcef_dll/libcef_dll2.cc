// Copyright (c) 2011 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.
//

#include "cef/include/cef_api_hash.h"

CEF_EXPORT const char* cef_api_hash(int version, int entry) {
  return version == CEF_API_VERSION && entry == 0 ? CEF_API_HASH_PLATFORM
                                                  : nullptr;
}
