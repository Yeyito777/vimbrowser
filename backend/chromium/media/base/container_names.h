// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MEDIA_BASE_CONTAINER_NAMES_H_
#define MEDIA_BASE_CONTAINER_NAMES_H_

#include <string_view>

#include "media/base/media_export.h"

namespace media {

namespace container_names {

// The containers FFmpeg is built with.
enum class MediaContainerName {
  kContainerUnknown,
  kContainerAAC,
  kContainerFLAC,
  kContainerMOV,
  kContainerMP3,
  kContainerOgg,
  kContainerWAV,
  kContainerWEBM,
};

// Whether the start of a file FFmpeg can't open is an HTTP Live Streaming
// playlist.
MEDIA_EXPORT bool IsHlsPlaylist(std::string_view data);

}  // namespace container_names

}  // namespace media

#endif  // MEDIA_BASE_CONTAINER_NAMES_H_
