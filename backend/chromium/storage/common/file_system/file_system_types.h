// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef STORAGE_COMMON_FILE_SYSTEM_FILE_SYSTEM_TYPES_H_
#define STORAGE_COMMON_FILE_SYSTEM_FILE_SYSTEM_TYPES_H_

#include "third_party/blink/public/platform/web_file_system_type.h"

namespace storage {

// See also GetFileSystemTypeString in file_system_util.h to convert the
// numeric value to a string name.
//
// The numeric values are not guaranteed to be stable across Chrome versions.
// Do not save them to persistent logs, preferences, etc.
enum FileSystemType {
  // Indicates uninitialized or invalid filesystem type.
  kFileSystemTypeUnknown = -1,

  // ------------------------------------------------------------------------
  // Public FileSystem types, that are embedded in filesystem: URL and exposed
  // to WebKit/renderer. Both Chrome and WebKit know how to handle these types.

  // Following two types are for TEMPORARY or PERSISTENT filesystems that
  // can be used by webapps via standard app-facing API
  // as defined in File API: Directories and System.
  // http://www.w3.org/TR/file-system-api/#temporary-vs.-persistent-storage
  // They are sandboxed filesystems; all the files in the filesystems are
  // placed under the profile directory with path obfuscation and quota
  // enforcement.
  kFileSystemTypeTemporary = blink::kWebFileSystemTypeTemporary,
  kFileSystemTypePersistent = blink::kWebFileSystemTypePersistent,

  // Indicates non-sandboxed isolated filesystem.
  kFileSystemTypeIsolated = blink::kWebFileSystemTypeIsolated,

  // A type filesystem: URLs can still name; nothing serves it.
  kFileSystemTypeExternal = blink::kWebFileSystemTypeExternal,

  // ------------------------------------------------------------------------
  // Private FileSystem types, that should not appear in filesystem: URL as
  // WebKit has no idea how to handle those types.
  //
  // One can register (mount) a new file system with a private file system type
  // using IsolatedContext.  Files in such file systems can be accessed via
  // the Isolated public file system type.
  // See the comments for IsolatedContext and/or FileSystemURL for more details.

  // Indicates a local filesystem where we can access files using local path.
  kFileSystemTypeLocal = 101,

  // Indicates a transient, isolated file system for dragged files (which could
  // contain multiple dragged paths in the virtual root).
  kFileSystemTypeDragged = 103,
};

}  // namespace storage

#endif  // STORAGE_COMMON_FILE_SYSTEM_FILE_SYSTEM_TYPES_H_
