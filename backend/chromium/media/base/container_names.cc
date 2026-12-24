// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "media/base/container_names.h"

namespace media {

namespace container_names {

bool IsHlsPlaylist(std::string_view data) {
  // Reference: Apple HTTP Live Streaming Overview (http://goo.gl/MIwxj).
  // Other playlists (like WinAmp) only have additional lines with #EXTINF
  // (http://en.wikipedia.org/wiki/M3U).
  return data.starts_with("#EXTM3U") &&
         (data.contains("#EXT-X-STREAM-INF:") ||
          data.contains("#EXT-X-TARGETDURATION:") ||
          data.contains("#EXT-X-MEDIA-SEQUENCE:"));
}

}  // namespace container_names

}  // namespace media
