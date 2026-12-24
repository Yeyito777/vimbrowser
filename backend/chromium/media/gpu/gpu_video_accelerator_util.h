// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MEDIA_GPU_GPU_VIDEO_ACCELERATOR_UTIL_H_
#define MEDIA_GPU_GPU_VIDEO_ACCELERATOR_UTIL_H_

#include "build/build_config.h"
#include "gpu/config/gpu_info.h"
#include "media/base/supported_video_decoder_config.h"
#include "media/gpu/media_gpu_export.h"

#if BUILDFLAG(IS_MAC)
#include "media/video/video_encode_accelerator.h"
#endif

namespace media {

class MEDIA_GPU_EXPORT GpuVideoAcceleratorUtil {
 public:
  static gpu::VideoDecodeAcceleratorSupportedProfiles
  ConvertMediaConfigsToGpuDecodeProfiles(
      const SupportedVideoDecoderConfigs& configs);

#if BUILDFLAG(IS_MAC)
  // Convert encoder media profiles to gpu profiles.
  static gpu::VideoEncodeAcceleratorSupportedProfiles
  ConvertMediaToGpuEncodeProfiles(
      const VideoEncodeAccelerator::SupportedProfiles& media_profiles);

  // Insert |new_profiles| into |media_profiles|, ensuring no duplicates are
  // inserted.
  static void InsertUniqueEncodeProfiles(
      const VideoEncodeAccelerator::SupportedProfiles& new_profiles,
      VideoEncodeAccelerator::SupportedProfiles* media_profiles);
#endif  // BUILDFLAG(IS_MAC)
};

}  // namespace media

#endif  // MEDIA_GPU_GPU_VIDEO_ACCELERATOR_UTIL_H_
