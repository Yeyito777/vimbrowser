// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_BOOKMARKS_BOOKMARK_DRAG_DROP_H_
#define CHROME_BROWSER_UI_BOOKMARKS_BOOKMARK_DRAG_DROP_H_

namespace chrome {

// Callback for implementing a system drag based on gathered bookmark drag data.
// Used in testing.
enum class BookmarkReorderDropTarget {
  kBookmarkBarView = 0,
  kBookmarkManagerAPI = 1,
  kBookmarkMenu = 2,
  kBookmarkSidePanel = 3,
  kMaxValue = kBookmarkSidePanel,
};
// LINT.ThenChange(/tools/metrics/histograms/metadata/bookmarks/enums.xml:BookmarkReorderDropTarget)

// Starts the process of dragging a folder of bookmarks.
}  // namespace chrome

#endif  // CHROME_BROWSER_UI_BOOKMARKS_BOOKMARK_DRAG_DROP_H_
