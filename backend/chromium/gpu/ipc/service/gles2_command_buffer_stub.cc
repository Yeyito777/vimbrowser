// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "gpu/ipc/service/gles2_command_buffer_stub.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/hash/hash.h"
#include "base/json/json_writer.h"
#include "base/memory/memory_pressure_listener.h"
#include "base/memory/unsafe_shared_memory_region.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/trace_event/trace_event.h"
#include "build/build_config.h"
#include "gpu/command_buffer/common/constants.h"
#include "gpu/command_buffer/common/mailbox.h"
#include "gpu/command_buffer/common/swap_buffers_flags.h"
#include "gpu/command_buffer/service/logger.h"
#include "gpu/command_buffer/service/memory_tracking.h"
#include "gpu/command_buffer/service/scheduler.h"
#include "gpu/command_buffer/service/service_utils.h"
#include "gpu/command_buffer/service/transfer_buffer_manager.h"
#include "gpu/config/gpu_crash_keys.h"
#include "gpu/ipc/service/gpu_channel.h"
#include "gpu/ipc/service/gpu_channel_manager.h"
#include "gpu/ipc/service/gpu_channel_manager_delegate.h"
#include "gpu/ipc/service/gpu_watchdog_thread.h"
#include "gpu/ipc/service/image_transport_surface.h"
#include "ui/gfx/gpu_fence.h"
#include "ui/gfx/gpu_fence_handle.h"
#include "ui/gfx/switches.h"
#include "ui/gl/gl_bindings.h"
#include "ui/gl/gl_context.h"
#include "ui/gl/gl_features.h"
#include "ui/gl/gl_implementation.h"
#include "ui/gl/gl_surface_egl.h"
#include "ui/gl/gl_switches.h"
#include "ui/gl/gl_utils.h"
#include "ui/gl/init/gl_factory.h"

namespace gpu {

GLES2CommandBufferStub::GLES2CommandBufferStub(
    GpuChannel* channel,
    const mojom::CreateCommandBufferParams& init_params,
    CommandBufferId command_buffer_id,
    SequenceId sequence_id,
    int32_t stream_id,
    int32_t route_id)
    : CommandBufferStub(channel,
                        init_params,
                        command_buffer_id,
                        sequence_id,
                        stream_id,
                        route_id),
      gles2_decoder_(nullptr) {}

GLES2CommandBufferStub::~GLES2CommandBufferStub() = default;

gpu::ContextResult GLES2CommandBufferStub::Initialize(
    const mojom::CreateCommandBufferParams& init_params,
    base::UnsafeSharedMemoryRegion shared_state_shm) {
  TRACE_EVENT0("gpu", "GLES2CommandBufferStub::Initialize");
  UpdateActiveUrl();

  const auto& attribs = *init_params.attribs->get_gles();

  GpuChannelManager* manager = channel_->gpu_channel_manager();
  DCHECK(manager);
  memory_tracker_ = CreateMemoryTracker();

  auto feature_info = base::MakeRefCounted<gles2::FeatureInfo>(
      manager->gpu_driver_bug_workarounds(), manager->gpu_feature_info());
  context_group_ = base::MakeRefCounted<gles2::ContextGroup>(
      manager->gpu_preferences(), memory_tracker_, feature_info,
      manager->watchdog() /* progress_reporter */, manager->gpu_feature_info(),
      manager->shared_image_manager());

  // If the `fail_if_major_perf_caveat` context creation attribute was true
  // and we are using a software renderer, fail.
  if (attribs.fail_if_major_perf_caveat) {
    auto* command_line = base::CommandLine::ForCurrentProcess();
    const auto useGL = command_line->GetSwitchValueASCII(switches::kUseGL);
    const auto useANGLE =
        command_line->GetSwitchValueASCII(switches::kUseANGLE);

    const bool is_software_webgl =
        (useGL == gl::kGLImplementationANGLEName) &&
        (useANGLE == gl::kANGLEImplementationSwiftShaderForWebGLName);

    if (is_software_webgl) {
      LOG(ERROR) << "ContextResult::kFatalFailure: "
                    "fail_if_major_perf_caveat + software gl";
      return gpu::ContextResult::kFatalFailure;
    }
  }

  command_buffer_ =
      std::make_unique<CommandBufferService>(this, memory_tracker_);
  auto decoder = gles2::GLES2Decoder::Create(
      this, command_buffer_.get(), manager->outputter(), context_group_.get());
  gles2_decoder_ = decoder.get();
  set_decoder_context(std::move(decoder));

  scoped_sync_point_client_state_ =
      channel_->scheduler()->CreateSyncPointClientState(
          sequence_id_, CommandBufferNamespace::GPU_IO, command_buffer_id_);

  surface_ = manager->default_offscreen_surface();
  if (!surface_) {
    LOG(ERROR) << "ContextResult::kFatalFailure: GL is not available.";
    return gpu::ContextResult::kFatalFailure;
  }

  // Only share with other contexts in the explicitly requested share group.
  auto share_group = base::MakeRefCounted<gl::GLShareGroup>();

  scoped_refptr<gl::GLContext> context = gl::init::CreateGLContext(
      share_group.get(), surface_.get(),
      GenerateGLContextAttribsForDecoder(attribs.context_type,
                                         context_group_.get()));
  if (!context) {
    // TODO(piman): This might not be fatal, we could recurse into
    // CreateGLContext to get more info, tho it should be exceedingly
    // rare and may not be recoverable anyway.
    LOG(ERROR) << "ContextResult::kFatalFailure: Failed to create context.";
    return gpu::ContextResult::kFatalFailure;
  }

  manager->gpu_feature_info().ApplyToGLContext(context.get());

  if (!context->MakeCurrent(surface_.get())) {
    LOG(ERROR) << "ContextResult::kTransientFailure: "
                  "Failed to make context current.";
    return gpu::ContextResult::kTransientFailure;
  }

  if (!context_group_->has_program_cache()) {
    context_group_->set_program_cache(manager->program_cache());
  }

  // Initialize the decoder with either the view or pbuffer GLContext.
  auto result = gles2_decoder_->Initialize(
      surface_, context, /*offscreen=*/true, attribs.context_type,
      attribs.lose_context_when_out_of_memory);
  if (result != gpu::ContextResult::kSuccess) {
    DLOG(ERROR) << "Failed to initialize decoder.";
    return result;
  }

  if (manager->gpu_preferences().enable_gpu_service_logging) {
    gles2_decoder_->SetLogCommands(true);
  }

  const size_t kSharedStateSize = sizeof(CommandBufferSharedState);
  base::WritableSharedMemoryMapping shared_state_mapping =
      shared_state_shm.MapAt(0, kSharedStateSize);
  if (!shared_state_mapping.IsValid()) {
    LOG(ERROR) << "ContextResult::kFatalFailure: "
                  "Failed to map shared state buffer.";
    return gpu::ContextResult::kFatalFailure;
  }
  command_buffer_->SetSharedStateBuffer(MakeBackingFromSharedMemory(
      std::move(shared_state_shm), std::move(shared_state_mapping)));

  if (!active_url_.is_empty()) {
    manager->delegate()->DidCreateOffscreenContext(active_url_.url());
  }

  manager->delegate()->DidCreateContextSuccessfully();
  initialized_ = true;
  return gpu::ContextResult::kSuccess;
}

base::WeakPtr<CommandBufferStub> GLES2CommandBufferStub::AsWeakPtr() {
  return weak_ptr_factory_.GetWeakPtr();
}

}  // namespace gpu
