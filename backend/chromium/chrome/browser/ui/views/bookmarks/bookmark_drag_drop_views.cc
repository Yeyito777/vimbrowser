// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <utility>

#include "chrome/browser/ui/bookmarks/bookmark_drag_drop.h"
#include "components/bookmarks/browser/bookmark_node_data.h"

using bookmarks::BookmarkModel;
using bookmarks::BookmarkNode;

namespace chrome {

// vimbrowser: gutted (anonymous-namespace helpers dropped).

void DragBookmarks(Profile* profile, const BookmarkDragParams& params) {}

void DragBookmarksForTest(Profile* profile,
                          const BookmarkDragParams& params,
                          DoBookmarkDragCallback do_drag_callback) {}

}  // namespace chrome

