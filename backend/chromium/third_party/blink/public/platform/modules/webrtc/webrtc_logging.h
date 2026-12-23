// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_PUBLIC_PLATFORM_MODULES_WEBRTC_WEBRTC_LOGGING_H_
#define THIRD_PARTY_BLINK_PUBLIC_PLATFORM_MODULES_WEBRTC_WEBRTC_LOGGING_H_

#include <stdarg.h>

#include <string>

#include "base/compiler_specific.h"
#include "third_party/blink/public/platform/web_common.h"

namespace blink {

// Writes |message| to the verbose log. May be called on any thread.
void BLINK_PLATFORM_EXPORT WebRtcLogMessage(const std::string& message);

// Helper methods which wraps calls to WebRtcLogMessage() using different
// printf-like inputs allowing the user to create log messages with a similar
// syntax as for printf format specifiers. These mathods use different versions
// of base::StringPrintf() internally and can also prepend the logged string
// with a |prefix| string and/or append a formated this pointer in |thiz|.

// Example: WebRtcLog("%s({foo=%d})", "Foo", 10) <=>
// WebRtcLogMessage("Foo({foo=10})")
PRINTF_FORMAT(1, 2)
void BLINK_PLATFORM_EXPORT WebRtcLog(const char* format, ...);

// Example: WebRtcLog(this, "%s({foo=%d})", "Foo", 10) <=>
// WebRtcLogMessage("Foo({foo=10}) [this=0x24514CB47A0]")
PRINTF_FORMAT(2, 3)
void BLINK_PLATFORM_EXPORT WebRtcLog(void* thiz, const char* format, ...);

// Example: WebRtcLog("RTC::", this, "%s({foo=%d})", "Foo", 10) <=>
// WebRtcLogMessage("RTC::Foo({foo=10}) [this=0x24514CB47A0]")
PRINTF_FORMAT(3, 4)
void BLINK_PLATFORM_EXPORT WebRtcLog(const char* prefix,
                                     void* thiz,
                                     const char* format,
                                     ...);
}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_PLATFORM_MODULES_WEBRTC_WEBRTC_LOGGING_H_
