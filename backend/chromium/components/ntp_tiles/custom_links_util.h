// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_NTP_TILES_CUSTOM_LINKS_UTIL_H_
#define COMPONENTS_NTP_TILES_CUSTOM_LINKS_UTIL_H_

#include <algorithm>
#include <vector>

#include "url/gurl.h"

namespace ntp_tiles::custom_links_util {

// Restores the previous state of the list of links. Used to undo the previous
// action (add, edit, delete, etc.). Returns false and does nothing if there is
// no previous state to restore.
template <typename T>
bool UndoAction(std::vector<T>& current_links,
                std::optional<std::vector<T>>& previous_links) {
  if (!previous_links.has_value()) {
    return false;
  }

  // Replace the current links with the previous state.
  current_links = *previous_links;
  previous_links = std::nullopt;
  return true;
}

/// Returns an iterator into |custom_links|.
template <typename T>
std::vector<T>::iterator FindLinkWithUrl(std::vector<T>& current_links,
                                         const GURL& url) {
  return std::ranges::find(current_links, url, &T::url);
}

}  // namespace ntp_tiles::custom_links_util

#endif  // COMPONENTS_NTP_TILES_CUSTOM_LINKS_UTIL_H_
