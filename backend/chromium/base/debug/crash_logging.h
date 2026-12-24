// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_DEBUG_CRASH_LOGGING_H_
#define BASE_DEBUG_CRASH_LOGGING_H_

#include <stddef.h>

// Not used here: files that include this header rely on it for <iosfwd>,
// <memory>, base_export.h and raw_ptr.h.
#include <iosfwd>
#include <memory>
#include <string_view>
#include <type_traits>

#include "base/base_export.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_number_conversions.h"

namespace base {
namespace debug {

// Crash keys name values to be sent along with a crash report. vimbrowser makes
// no crash reports (vimbrowser_crashpad=false, use_crash_key_stubs=true), so
// nothing stores or prints a key: the functions here do nothing, and the
// SCOPED_CRASH_KEY_ macros check their key names and types but don't evaluate
// the value.

// The maximum length for a crash key's value must be one of the following
// pre-determined values.
enum class CrashKeySize {
  Size32 = 32,
  Size64 = 64,
  Size256 = 256,
  Size1024 = 1024,
};

struct CrashKeyString;

constexpr CrashKeyString* AllocateCrashKeyString(const char name[],
                                                 CrashKeySize size) {
  return nullptr;
}
constexpr void SetCrashKeyString(CrashKeyString* crash_key,
                                 std::string_view value) {}
constexpr void ClearCrashKeyString(CrashKeyString* crash_key) {}

class [[nodiscard]] ScopedCrashKeyString {
 public:
  ScopedCrashKeyString(CrashKeyString* crash_key, std::string_view value) {}
  ScopedCrashKeyString(ScopedCrashKeyString&& other) {}
  // Not defaulted, so that a scoper isn't reported as an unused variable.
  ~ScopedCrashKeyString() {}

  ScopedCrashKeyString(const ScopedCrashKeyString&) = delete;
  ScopedCrashKeyString& operator=(const ScopedCrashKeyString&) = delete;
  ScopedCrashKeyString& operator=(ScopedCrashKeyString&&) = delete;
};

// `category` and `name` are string literals. The names keep the limits crash
// reporters have: less than 40 characters, and no ':'.
#define SCOPED_CRASH_KEY_STRING_INTERNAL(category, name, data)          \
  static_assert(::std::size(category "-" name) < 40,                    \
                "Crash key names must be shorter than 40 characters."); \
  static_assert(::std::string_view(category "-" name).find(':') ==      \
                    ::std::string_view::npos,                           \
                "Crash key names must not contain the ':' character."); \
  (true ? static_cast<void>(0)                                          \
        : static_cast<void>(::std::string_view(data)))

#define SCOPED_CRASH_KEY_STRING32(category, name, data) \
  SCOPED_CRASH_KEY_STRING_INTERNAL(category, name, (data))
#define SCOPED_CRASH_KEY_STRING64(category, name, data) \
  SCOPED_CRASH_KEY_STRING_INTERNAL(category, name, (data))
#define SCOPED_CRASH_KEY_STRING256(category, name, data) \
  SCOPED_CRASH_KEY_STRING_INTERNAL(category, name, (data))
#define SCOPED_CRASH_KEY_STRING1024(category, name, data) \
  SCOPED_CRASH_KEY_STRING_INTERNAL(category, name, (data))

#define SCOPED_CRASH_KEY_BOOL(category, name, data)                       \
  static_assert(std::is_same_v<std::decay_t<decltype(data)>, bool>,       \
                "SCOPED_CRASH_KEY_BOOL must be passed a boolean value."); \
  SCOPED_CRASH_KEY_STRING32(category, name, (data) ? "true" : "false")

#define SCOPED_CRASH_KEY_NUMBER(category, name, data) \
  SCOPED_CRASH_KEY_STRING32(category, name, ::base::NumberToString(data))

}  // namespace debug
}  // namespace base

#endif  // BASE_DEBUG_CRASH_LOGGING_H_
