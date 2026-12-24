// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MEDIA_BASE_DEMUXER_MEMORY_LIMIT_H_
#define MEDIA_BASE_DEMUXER_MEMORY_LIMIT_H_

#include <stddef.h>

#include "base/byte_count.h"
#include "build/build_config.h"
#include "media/base/audio_decoder_config.h"
#include "media/base/demuxer.h"
#include "media/base/media_export.h"
#include "media/base/video_decoder_config.h"

namespace media {

// The maximum amount of data (in bytes) a demuxer can keep in memory, for a
// particular type of stream.
MEDIA_EXPORT base::ByteCount GetDemuxerStreamAudioMemoryLimit(
    const AudioDecoderConfig* audio_config);
MEDIA_EXPORT base::ByteCount GetDemuxerStreamVideoMemoryLimit(
    DemuxerType demuxer_type,
    const VideoDecoderConfig* video_config);

// The maximum amount of data (in bytes) a demuxer can keep in memory overall.
MEDIA_EXPORT base::ByteCount GetDemuxerMemoryLimit(DemuxerType demuxer_type);

namespace internal {

// These values should not be used directly, they are selected by functions
// above based on platform capabilities.

// Default audio memory limit: 12MB (5 minutes of 320Kbps content).
// Medium audio memory limit: 5MB.
// Low audio memory limit: 2MB (1 minute of 256Kbps content).
inline constexpr base::ByteCount kDemuxerStreamAudioMemoryLimitDefault =
    base::MiB(12);
inline constexpr base::ByteCount kDemuxerStreamAudioMemoryLimitMedium =
    base::MiB(5);
inline constexpr base::ByteCount kDemuxerStreamAudioMemoryLimitLow =
    base::MiB(2);

// Default video memory limit: 150MB (5 minutes of 4Mbps content).
// Medium video memory limit: 80MB.
// Low video memory limit: 30MB (1 minute of 4Mbps content).
inline constexpr base::ByteCount kDemuxerStreamVideoMemoryLimitDefault =
    base::MiB(150);
inline constexpr base::ByteCount kDemuxerStreamVideoMemoryLimitMedium =
    base::MiB(80);
inline constexpr base::ByteCount kDemuxerStreamVideoMemoryLimitLow =
    base::MiB(30);

}  // namespace internal

}  // namespace media

#endif  // MEDIA_BASE_DEMUXER_MEMORY_LIMIT_H_
