// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "media/gpu/gpu_video_encode_accelerator_factory.h"


#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "build/build_config.h"
#include "gpu/config/gpu_driver_bug_workarounds.h"
#include "gpu/config/gpu_preferences.h"
#include "media/base/encoder_status.h"
#include "media/base/media_log.h"
#include "media/base/media_switches.h"
#include "media/base/media_util.h"
#include "media/gpu/buildflags.h"
#include "media/gpu/gpu_video_accelerator_util.h"
#include "media/gpu/macros.h"
#include "media/video/video_encode_accelerator.h"

#include "media/gpu/mac/vt_video_encode_accelerator_mac.h"

namespace media {

namespace {

VideoEncodeAccelerator::SupportedProfiles GetSupportedProfilesInternal(
    const gpu::GpuPreferences& gpu_preferences) {
  if (gpu_preferences.disable_accelerated_video_encode) {
    return VideoEncodeAccelerator::SupportedProfiles();
  }

  VideoEncodeAccelerator::SupportedProfiles profiles;
  GpuVideoAcceleratorUtil::InsertUniqueEncodeProfiles(
      base::WrapUnique<VideoEncodeAccelerator>(new VTVideoEncodeAccelerator())
          ->GetSupportedProfiles(),
      &profiles);
  return profiles;
}

}  // anonymous namespace

// static
MEDIA_GPU_EXPORT EncoderStatus::Or<std::unique_ptr<VideoEncodeAccelerator>>
GpuVideoEncodeAcceleratorFactory::CreateVEA(
    const VideoEncodeAccelerator::Config& config,
    VideoEncodeAccelerator::Client* client,
    const gpu::GpuPreferences& gpu_preferences,
    const gpu::GpuDriverBugWorkarounds& gpu_workarounds,
    const gpu::GPUInfo::GPUDevice& gpu_device,
    std::unique_ptr<MediaLog> media_log,
    GetCommandBufferHelperCB get_command_buffer_helper_cb,
    scoped_refptr<base::SingleThreadTaskRunner> gpu_task_runner) {
  // NullMediaLog silently and safely does nothing.
  if (!media_log)
    media_log = std::make_unique<media::NullMediaLog>();

  if (gpu_preferences.disable_accelerated_video_encode) {
    return EncoderStatus::Codes::kEncoderInitializationError;
  }

  auto vea =
      base::WrapUnique<VideoEncodeAccelerator>(new VTVideoEncodeAccelerator());
  if (!get_command_buffer_helper_cb.is_null()) {
    vea->SetCommandBufferHelperCB(get_command_buffer_helper_cb,
                                  gpu_task_runner);
  }
  if (auto status = vea->Initialize(config, client, media_log->Clone());
      !status.is_ok()) {
    DLOG(ERROR) << "VEA initialize failed (" << config.AsHumanReadableString()
                << "): " << status.message();
    return std::move(status);
  }
  return vea;
}

// static
MEDIA_GPU_EXPORT VideoEncodeAccelerator::SupportedProfiles
GpuVideoEncodeAcceleratorFactory::GetSupportedProfiles(
    const gpu::GpuPreferences& gpu_preferences,
    const gpu::GpuDriverBugWorkarounds& gpu_workarounds,
    const gpu::GPUInfo::GPUDevice& gpu_device) {
  // Cache the supported profiles so that they will not be computed more than
  // once per GPU process. It is assumed that |gpu_preferences| do not change
  // between calls.
  static base::NoDestructor<VideoEncodeAccelerator::SupportedProfiles> profiles(
      GetSupportedProfilesInternal(gpu_preferences));

  return *profiles;
}

}  // namespace media
