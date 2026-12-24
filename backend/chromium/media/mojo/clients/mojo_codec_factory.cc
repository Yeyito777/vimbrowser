// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "media/mojo/clients/mojo_codec_factory.h"

#include <memory>
#include <optional>

#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "base/synchronization/lock.h"
#include "base/task/bind_post_task.h"
#include "base/task/sequenced_task_runner.h"
#include "build/build_config.h"
#include "media/base/decoder.h"
#include "media/base/media_log.h"
#include "media/base/overlay_info.h"
#include "media/base/supported_video_decoder_config.h"
#include "media/mojo/clients/mojo_video_decoder.h"
#include "media/video/gpu_video_accelerator_factories.h"

#if BUILDFLAG(IS_MAC)
#include "media/mojo/clients/mojo_video_encode_accelerator.h"
#endif

namespace media {

MojoCodecFactory::MojoCodecFactory(
    scoped_refptr<base::SequencedTaskRunner> media_task_runner,
    scoped_refptr<viz::ContextProviderCommandBuffer> context_provider,
    bool video_decode_accelerator_enabled,
#if BUILDFLAG(IS_MAC)
    bool video_encode_accelerator_enabled,
    mojo::PendingRemote<mojom::VideoEncodeAcceleratorProvider>
        pending_vea_provider_remote,
#endif  // BUILDFLAG(IS_MAC)
    mojo::PendingRemote<mojom::InterfaceFactory>
        pending_interface_factory_remote)
    : media_task_runner_(std::move(media_task_runner)),
      context_provider_(std::move(context_provider)),
      video_decode_accelerator_enabled_(video_decode_accelerator_enabled)
#if BUILDFLAG(IS_MAC)
      ,
      video_encode_accelerator_enabled_(video_encode_accelerator_enabled)
#endif  // BUILDFLAG(IS_MAC)
{
  media_task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&MojoCodecFactory::BindOnTaskRunner,
                                base::Unretained(this),
#if BUILDFLAG(IS_MAC)
                                std::move(pending_vea_provider_remote),
#endif  // BUILDFLAG(IS_MAC)
                                std::move(pending_interface_factory_remote)));
}

MojoCodecFactory::~MojoCodecFactory() = default;

std::unique_ptr<VideoDecoder> MojoCodecFactory::CreateVideoDecoder(
    GpuVideoAcceleratorFactories* gpu_factories,
    MediaLog* media_log,
    RequestOverlayInfoCB request_overlay_info_cb,
    const gfx::ColorSpace& rendering_color_space) {
  DCHECK(video_decode_accelerator_enabled_);
  DCHECK(interface_factory_.is_bound());

  mojo::PendingRemote<mojom::VideoDecoder> video_decoder;
  interface_factory_->CreateVideoDecoder(
      video_decoder.InitWithNewPipeAndPassReceiver());
  return std::make_unique<MojoVideoDecoder>(
      media_task_runner_, gpu_factories, media_log, std::move(video_decoder),
      std::move(request_overlay_info_cb), rendering_color_space);
}

#if BUILDFLAG(IS_MAC)
std::unique_ptr<VideoEncodeAccelerator>
MojoCodecFactory::CreateVideoEncodeAccelerator() {
  DCHECK(video_encode_accelerator_enabled_);
  DCHECK(media_task_runner_->RunsTasksInCurrentSequence());
  DCHECK(vea_provider_.is_bound());
  DCHECK(!channel_token_.is_empty());

  base::AutoLock lock(supported_profiles_lock_);
  // When |supported_vea_profiles_| is empty, no hw encoder is available or
  // we have not yet gotten the supported profiles.
  if (!supported_vea_profiles_) {
    DVLOG(2) << "VEA's profiles have not yet been gotten";
  } else if (supported_vea_profiles_->empty()) {
    // There is no profile supported by VEA.
    return nullptr;
  }

  mojom::EncodeCommandBufferIdPtr command_buffer_id =
      mojom::EncodeCommandBufferId::New();
  command_buffer_id->channel_token = channel_token_;
  command_buffer_id->route_id = route_id_;
  mojo::PendingRemote<mojom::VideoEncodeAccelerator> vea;
  vea_provider_->CreateVideoEncodeAccelerator(
      std::move(command_buffer_id), vea.InitWithNewPipeAndPassReceiver());

  if (!vea) {
    return nullptr;
  }

  return base::WrapUnique<VideoEncodeAccelerator>(
      new MojoVideoEncodeAccelerator(std::move(vea)));
}

#endif  // BUILDFLAG(IS_MAC)

VideoDecoderType MojoCodecFactory::GetVideoDecoderType() {
  base::AutoLock lock(supported_profiles_lock_);
  return video_decoder_type_;
}

std::optional<SupportedVideoDecoderConfigs>
MojoCodecFactory::GetSupportedVideoDecoderConfigs() {
  base::AutoLock lock(supported_profiles_lock_);
  return supported_decoder_configs_;
}

#if BUILDFLAG(IS_MAC)
std::optional<VideoEncodeAccelerator::SupportedProfiles>
MojoCodecFactory::GetVideoEncodeAcceleratorSupportedProfiles() {
  base::AutoLock lock(supported_profiles_lock_);
  return supported_vea_profiles_;
}
#endif  // BUILDFLAG(IS_MAC)

GpuVideoAcceleratorFactories::Supported
MojoCodecFactory::IsDecoderConfigSupported(const VideoDecoderConfig& config) {
  base::AutoLock lock(supported_profiles_lock_);
  return supported_decoder_configs_
             ? std::ranges::any_of(*supported_decoder_configs_,
                                   [&](const auto& supported) {
                                     return supported.Matches(config);
                                   })
                   ? GpuVideoAcceleratorFactories::Supported::kTrue
                   : GpuVideoAcceleratorFactories::Supported::kFalse
             : GpuVideoAcceleratorFactories::Supported::kUnknown;
}

bool MojoCodecFactory::IsDecoderSupportKnown() {
  base::AutoLock lock(supported_profiles_lock_);
  return decoder_support_notifier_.is_notified();
}

#if BUILDFLAG(IS_MAC)
bool MojoCodecFactory::IsEncoderSupportKnown() {
  base::AutoLock lock(supported_profiles_lock_);
  return encoder_support_notifier_.is_notified();
}
#endif  // BUILDFLAG(IS_MAC)

void MojoCodecFactory::NotifyDecoderSupportKnown(base::OnceClosure callback) {
  base::AutoLock lock(supported_profiles_lock_);
  decoder_support_notifier_.Register(
      base::BindPostTaskToCurrentDefault(std::move(callback)));
}

#if BUILDFLAG(IS_MAC)
void MojoCodecFactory::NotifyEncoderSupportKnown(base::OnceClosure callback) {
  base::AutoLock lock(supported_profiles_lock_);
  encoder_support_notifier_.Register(
      base::BindPostTaskToCurrentDefault(std::move(callback)));
}

void MojoCodecFactory::OnChannelTokenReady(const base::UnguessableToken& token,
                                           int32_t route_id) {
  base::AutoLock lock(supported_profiles_lock_);
  channel_token_ = token;
  route_id_ = route_id;
  // If encoder support failed, Notify may have already been
  // called.  Explicitly check to see if Notify has been called.
  if (IsEncoderReady() && !encoder_support_notifier_.is_notified()) {
    encoder_support_notifier_.Notify();
  }
}

#endif  // BUILDFLAG(IS_MAC)

MojoCodecFactory::Notifier::Notifier() = default;
MojoCodecFactory::Notifier::~Notifier() = default;

void MojoCodecFactory::Notifier::Register(base::OnceClosure callback) {
  if (is_notified_) {
    std::move(callback).Run();
    return;
  }
  callbacks_.push_back(std::move(callback));
}

void MojoCodecFactory::Notifier::Notify() {
  DCHECK(!is_notified_);
  is_notified_ = true;
  while (!callbacks_.empty()) {
    std::move(callbacks_.back()).Run();
    callbacks_.pop_back();
  }
}

void MojoCodecFactory::OnDecoderSupportFailed() {
  base::AutoLock lock(supported_profiles_lock_);
  if (decoder_support_notifier_.is_notified()) {
    return;
  }
  supported_decoder_configs_ = SupportedVideoDecoderConfigs();
  decoder_support_notifier_.Notify();
}

void MojoCodecFactory::OnGetSupportedDecoderConfigs(
    const SupportedVideoDecoderConfigs& supported_configs,
    VideoDecoderType decoder_type) {
  base::AutoLock lock(supported_profiles_lock_);
  video_decoder_.reset();
  supported_decoder_configs_.emplace(supported_configs);
  video_decoder_type_ = decoder_type;
  // Already notified when binding the context failed.
  if (!decoder_support_notifier_.is_notified()) {
    decoder_support_notifier_.Notify();
  }
}

#if BUILDFLAG(IS_MAC)
void MojoCodecFactory::OnEncoderSupportFailed() {
  base::AutoLock lock(supported_profiles_lock_);
  if (encoder_support_notifier_.is_notified()) {
    return;
  }
  supported_vea_profiles_ = VideoEncodeAccelerator::SupportedProfiles();
  encoder_support_notifier_.Notify();
}

void MojoCodecFactory::OnGetVideoEncodeAcceleratorSupportedProfiles(
    const VideoEncodeAccelerator::SupportedProfiles& supported_profiles) {
  base::AutoLock lock(supported_profiles_lock_);
  supported_vea_profiles_ = supported_profiles;
  if (IsEncoderReady()) {
    encoder_support_notifier_.Notify();
  }
}

bool MojoCodecFactory::IsEncoderReady() {
  return supported_vea_profiles_ && !channel_token_.is_empty();
}

#endif  // BUILDFLAG(IS_MAC)

void MojoCodecFactory::BindOnTaskRunner(
#if BUILDFLAG(IS_MAC)
    mojo::PendingRemote<mojom::VideoEncodeAcceleratorProvider>
        pending_vea_provider_remote,
#endif  // BUILDFLAG(IS_MAC)
    mojo::PendingRemote<mojom::InterfaceFactory>
        pending_interface_factory_remote) {
  DCHECK(media_task_runner_->RunsTasksInCurrentSequence());
  DCHECK(context_provider_);

  interface_factory_.Bind(std::move(pending_interface_factory_remote));
#if BUILDFLAG(IS_MAC)
  vea_provider_.Bind(std::move(pending_vea_provider_remote));
#endif  // BUILDFLAG(IS_MAC)

  const bool context_bound = context_provider_->BindToCurrentSequence() ==
                             gpu::ContextResult::kSuccess;
  if (!context_bound) {
    OnDecoderSupportFailed();
  }

#if BUILDFLAG(IS_MAC)
  if (context_bound && video_encode_accelerator_enabled_) {
    // The remote might be disconnected if the encoding process crashes, for
    // example a GPU driver failure. Set a disconnect handler to watch these
    // types of failures and treat them as if there are no supported encoder
    // profiles.
    // Unretained is safe since MojoCodecFactory is never destroyed.
    // It lives until the process shuts down.
    vea_provider_.set_disconnect_handler(base::BindOnce(
        &MojoCodecFactory::OnEncoderSupportFailed, base::Unretained(this)));
    vea_provider_->GetVideoEncodeAcceleratorSupportedProfiles(base::BindOnce(
        &MojoCodecFactory::OnGetVideoEncodeAcceleratorSupportedProfiles,
        base::Unretained(this)));
  } else {
    OnEncoderSupportFailed();
  }
#endif  // BUILDFLAG(IS_MAC)

  if (!video_decode_accelerator_enabled_) {
    OnDecoderSupportFailed();
    return;
  }

  // Note: This is a bit of a hack, since we don't specify the implementation
  // before asking for the map of supported configs.  We do this because it
  // (a) saves an ipc call, and (b) makes the return of those configs atomic.
  //
  // The remote might be disconnected if the decoding process crashes, for
  // example a GPU driver failure. Set a disconnect handler to watch these
  // types of failures and treat them as if there are no supported decoder
  // configs.
  // Unretained is safe since MojoCodecFactory is never destroyed.
  // It lives until the process shuts down.
  mojo::Remote<mojom::VideoDecoder> video_decoder;
  interface_factory_->CreateVideoDecoder(
      video_decoder.BindNewPipeAndPassReceiver());
  video_decoder.set_disconnect_handler(base::BindOnce(
      &MojoCodecFactory::OnDecoderSupportFailed, base::Unretained(this)));
  video_decoder->GetSupportedConfigs(base::BindOnce(
      &MojoCodecFactory::OnGetSupportedDecoderConfigs, base::Unretained(this)));
  video_decoder_ = std::move(video_decoder);
}

}  // namespace media
