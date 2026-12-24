// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_CRX_FILE_ID_UTIL_H_
#define COMPONENTS_CRX_FILE_ID_UTIL_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>

#include "base/containers/span.h"

namespace base {
class FilePath;
}

namespace crx_file::id_util {

// The number of bytes in a legal id.
extern const size_t kIdSize;

// Generates an extension ID from an input string. The same input string will
// always generate the same output ID.
std::string GenerateId(std::string_view input);

// Generates an extension ID from arbitrary input. The same input will always
// generate the same output ID.
std::string GenerateId(base::span<const uint8_t> input);

// Generates an ID from a HEX string. The same input string will always generate
// the same output ID.
std::string GenerateIdFromHex(const std::string& input);

// Generates an ID from the first `kIdSize` bytes of a SHA256 hash.
// `span` must be at least `kIdSize` bytes.
std::string GenerateIdFromHash(base::span<const uint8_t> hash);

// Checks if `id` is a valid extension-id. Extension-ids are used for anything
// that comes in a CRX file, including apps, extensions, and components.
bool IdIsValid(std::string_view id);

}  // namespace crx_file::id_util

#endif  // COMPONENTS_CRX_FILE_ID_UTIL_H_
