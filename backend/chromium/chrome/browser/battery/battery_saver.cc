// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "battery_saver.h"

#include <optional>

#include "base/check_is_test.h"
#include "build/build_config.h"
#include "content/public/browser/browser_thread.h"

#if BUILDFLAG(IS_ANDROID)
#include <jni.h>
#include "chrome/browser/battery/android/jni_headers/BatterySaverOSSetting_jni.h"
#endif

namespace {
}  // namespace

namespace battery {

bool IsBatterySaverEnabled() {
#if BUILDFLAG(IS_ANDROID)
  JNIEnv* env = jni_zero::AttachCurrentThread();
  return battery::android::Java_BatterySaverOSSetting_isBatterySaverEnabled(
      env);
#else
  return false;
#endif
}

}  // namespace battery

#if BUILDFLAG(IS_ANDROID)
DEFINE_JNI(BatterySaverOSSetting)
#endif
