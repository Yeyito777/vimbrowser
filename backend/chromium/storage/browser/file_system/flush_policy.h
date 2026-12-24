// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef STORAGE_BROWSER_FILE_SYSTEM_FLUSH_POLICY_H_
#define STORAGE_BROWSER_FILE_SYSTEM_FLUSH_POLICY_H_

namespace storage {

// Option for specifying if flush or disk sync operation is wanted after
// writing.
enum class FlushPolicy {
  // Specify this policy if flushing is required
  // in order to commit written data.
  //
  // Note that syncing is only invoked via FileStreamWriter::Flush() and via
  // base::File::Flush() for native files. Hence, syncing will not be performed
  // for copying within non-native file systems as well as for non-native
  // copies performed with snapshots.
  FLUSH_ON_COMPLETION,

  // Specify this policy if no flushing is required after a writing operation is
  // completed.
  NO_FLUSH_ON_COMPLETION
};

}  // namespace storage

#endif  // STORAGE_BROWSER_FILE_SYSTEM_FLUSH_POLICY_H_
