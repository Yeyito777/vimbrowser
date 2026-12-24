/*
 *  Copyright (c) 2018 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/platform_thread_types.h"

// IWYU pragma: begin_keep
#if defined(WEBRTC_LINUX)
#include <linux/prctl.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

#if !defined(WEBRTC_ARCH_ARM64)
#include <asm/unistd_64.h>
#endif
#endif

// IWYU pragma: end_keep

namespace webrtc {

PlatformThreadId CurrentThreadId() {
#if defined(WEBRTC_MAC)
  return pthread_mach_thread_np(pthread_self());
#elif defined(WEBRTC_LINUX)
  return syscall(__NR_gettid);
#elif defined(__EMSCRIPTEN__)
  return static_cast<PlatformThreadId>(pthread_self());
#else
  // Default implementation for nacl and solaris.
  return reinterpret_cast<PlatformThreadId>(pthread_self());
#endif
}

PlatformThreadRef CurrentThreadRef() {
  return pthread_self();
}

bool IsThreadRefEqual(const PlatformThreadRef& a, const PlatformThreadRef& b) {
  return pthread_equal(a, b);
}

void SetCurrentThreadName(const char* name) {
#if defined(WEBRTC_LINUX)
  prctl(PR_SET_NAME, reinterpret_cast<unsigned long>(name));  // NOLINT
#elif defined(WEBRTC_MAC)
  pthread_setname_np(name);
#endif
}

}  // namespace webrtc
