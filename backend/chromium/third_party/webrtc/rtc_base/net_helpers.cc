/*
 *  Copyright 2008 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/net_helpers.h"

#include <arpa/inet.h>

#include <string>

#include "absl/strings/string_view.h"

namespace webrtc {

const char* inet_ntop(int af, const void* src, char* dst, socklen_t size) {
  return ::inet_ntop(af, src, dst, size);
}

int inet_pton(int af, absl::string_view src, void* dst) {
  std::string src_str(src);
  return ::inet_pton(af, src_str.c_str(), dst);
}
}  // namespace webrtc
