// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_BOOKMARKS_COMMON_BOOKMARK_METRICS_H_
#define COMPONENTS_BOOKMARKS_COMMON_BOOKMARK_METRICS_H_

#include "base/time/time.h"

namespace bookmarks {

struct UrlLoadStats;
struct UserFolderLoadStats;

namespace metrics {
// Enum for possible sources for edits, reported through UMA. Present in
// enums.xml as BookmarkEditSource. New values should be added at the end
// and things should not be renumbered.
enum class BookmarkEditSource {
  kUser = 0,
  kExtension = 1,
  // No need to add a type for every possible scenario, we mainly care about if
  // the user did the edit.
  kOther = 2,
  kMaxValue = kOther,
};

// LINT.IfChange(StorageFileForUma)

// An enum class representing the two JSON files for storing bookmarks, used for
// suffixing metrics.
enum class StorageFileForUma {
  // Represents `kLocalOrSyncableBookmarksFileName`.
  kLocalOrSyncable,
  // Represents `kAccountBookmarksFileName`.
  kAccount,
};
// LINT.ThenChange(/tools/metrics/histograms/metadata/bookmarks/enums.xml:StorageFileForUma)

// LINT.IfChange(BookmarksFileLoadResult)

// These values are persisted to logs. Entries should not be renumbered and
// numeric values should never be reused.
// Indicates the result of the bookmarks file load.
enum class BookmarksFileLoadResult {
  kSuccess = 0,
  kFileMissing = 1,
  kContentLoadingFailed = 2,
  kDecryptionFailed = 3,
  kJSONParsingFailed = 4,
  kBookmarkCodecDecodingFailed = 5,
  kMaxValue = kBookmarkCodecDecodingFailed,
};
// LINT.ThenChange(/tools/metrics/histograms/metadata/bookmarks/enums.xml:BookmarksFileLoadResult)

}  // namespace metrics

}  // namespace bookmarks

#endif  // COMPONENTS_BOOKMARKS_COMMON_BOOKMARK_METRICS_H_
