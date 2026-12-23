// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <inttypes.h>

#include "third_party/blink/public/platform/modules/webrtc/webrtc_logging.h"

#include "base/logging.h"
#include "base/strings/stringprintf.h"

namespace blink {

namespace {

// Evaluated here so that --vmodule=webrtc_logging=1 covers every message.
bool IsLogEnabled() {
  return VLOG_IS_ON(1);
}

}  // namespace

void WebRtcLogMessage(const std::string& message) {
  VLOG(1) << message;
}

void WebRtcLog(const char* format, ...) {
  if (!IsLogEnabled()) {
    return;
  }
  va_list args;
  va_start(args, format);
  std::string msg(UNSAFE_TODO(base::StringPrintV(format, args)));
  va_end(args);
  WebRtcLogMessage(msg);
}

void WebRtcLog(void* thiz, const char* format, ...) {
  if (!IsLogEnabled()) {
    return;
  }
  va_list args;
  va_start(args, format);
  std::string msg(UNSAFE_TODO(base::StringPrintV(format, args)));
  va_end(args);
  base::StringAppendF(&msg, " [this=0x%" PRIXPTR "]",
                      reinterpret_cast<uintptr_t>(thiz));
  WebRtcLogMessage(msg);
}

void BLINK_PLATFORM_EXPORT WebRtcLog(const char* prefix,
                                     void* thiz,
                                     const char* format,
                                     ...) {
  if (!IsLogEnabled()) {
    return;
  }
  va_list args;
  va_start(args, format);
  std::string msg(prefix);
  UNSAFE_TODO(base::StringAppendV(&msg, format, args));
  va_end(args);
  base::StringAppendF(&msg, " [this=0x%" PRIXPTR "]",
                      reinterpret_cast<uintptr_t>(thiz));
  WebRtcLogMessage(msg);
}

}  // namespace blink
