// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "gpu/command_buffer/service/graphite_shared_context.h"

#include "base/logging.h"
#include "base/memory/ptr_util.h"
#include "base/metrics/histogram_macros.h"
#include "base/rand_util.h"
#include "components/crash/core/common/crash_key.h"
#include "gpu/command_buffer/common/shm_count.h"
#include "third_party/skia/include/core/SkColorSpace.h"
#include "third_party/skia/include/gpu/graphite/Context.h"

namespace gpu {

namespace {

constexpr size_t kMaxPendingRecordings = 100;

// This is emitted to UMA - values should not be reordered, only appended!
// LINT.IfChange(InsertRecordingStatusUma)
enum class InsertRecordingStatusUma {
  kSuccess,
  kInvalidRecording,
  kPromiseImageInstantiationFailed,
  kAddCommandsFailed,
  kAsyncShaderCompilesFailed,
  kOutOfOrderRecording,
  kMaxValue = kOutOfOrderRecording
};
// LINT.ThenChange(//tools/metrics/histograms/metadata/gpu/enums.xml:GraphiteInsertRecordingStatus)

InsertRecordingStatusUma InsertRecordingStatusUma(
    skgpu::graphite::InsertStatus insert_status) {
  // InsertStatus almost behaves like an enum class, but not quite since it can
  // convert to both bool and integer types and can't be used in a switch.
  if (insert_status == skgpu::graphite::InsertStatus::kSuccess) {
    return InsertRecordingStatusUma::kSuccess;
  } else if (insert_status ==
             skgpu::graphite::InsertStatus::kInvalidRecording) {
    return InsertRecordingStatusUma::kInvalidRecording;
  } else if (insert_status ==
             skgpu::graphite::InsertStatus::kPromiseImageInstantiationFailed) {
    return InsertRecordingStatusUma::kPromiseImageInstantiationFailed;
  } else if (insert_status ==
             skgpu::graphite::InsertStatus::kAddCommandsFailed) {
    return InsertRecordingStatusUma::kAddCommandsFailed;
  } else if (insert_status ==
             skgpu::graphite::InsertStatus::kAsyncShaderCompilesFailed) {
    return InsertRecordingStatusUma::kAsyncShaderCompilesFailed;
  } else if (insert_status ==
             skgpu::graphite::InsertStatus::kOutOfOrderRecording) {
    return InsertRecordingStatusUma::kOutOfOrderRecording;
  }
  NOTREACHED();
}

struct AsyncReadContext {
  GraphiteSharedContext::SkImageReadPixelsCallback old_callback;
  SkImage::ReadPixelsContext old_context;
};

void* CreateAsyncReadContext(
    GraphiteSharedContext::SkImageReadPixelsCallback old_callback,
    SkImage::ReadPixelsContext old_callbackContext) {
  return new AsyncReadContext(std::move(old_callback), old_callbackContext);
}

static void ReadPixelsCallback(
    void* ctx,
    std::unique_ptr<const SkSurface::AsyncReadResult> async_result) {
  auto context = base::WrapUnique(static_cast<AsyncReadContext*>(ctx));
  if (!context->old_callback) {
    return;
  }

  std::move(context->old_callback)
      .Run(context->old_context, std::move(async_result));
}

}  // namespace

GraphiteSharedContext::GraphiteSharedContext(
    std::unique_ptr<skgpu::graphite::Context> graphite_context,
    GpuProcessShmCount* use_shader_cache_shm_count,
    FlushCallback backend_flush_callback,
    MarkContextLostCallback mark_context_lost_callback)
    : graphite_context_(std::move(graphite_context)),
      use_shader_cache_shm_count_(use_shader_cache_shm_count),
      backend_flush_callback_(std::move(backend_flush_callback)),
      mark_context_lost_callback_(std::move(mark_context_lost_callback)) {
  DCHECK(graphite_context_);
}

GraphiteSharedContext::~GraphiteSharedContext() = default;

skgpu::BackendApi GraphiteSharedContext::backend() const {
  return graphite_context_->backend();
}

std::unique_ptr<skgpu::graphite::Recorder> GraphiteSharedContext::makeRecorder(
    const skgpu::graphite::RecorderOptions& options) {
  return graphite_context_->makeRecorder(options);
}

bool GraphiteSharedContext::insertRecording(
    const skgpu::graphite::InsertRecordingInfo& info) {
  if (!InsertRecordingImpl(info)) {
    return false;
  }

  num_pending_recordings_++;

  // Force submitting if there are too many pending recordings.
  if (num_pending_recordings_ >= kMaxPendingRecordings) {
    SubmitAndFlushBackendImpl(skgpu::graphite::SyncToCpu::kNo);
  }

  return true;
}

bool GraphiteSharedContext::InsertRecordingImpl(
    const skgpu::graphite::InsertRecordingInfo& info) {
  auto insert_status = graphite_context_->insertRecording(info);

  const bool simulating_insert_failure =
      info.fSimulatedStatus != skgpu::graphite::InsertStatus::kSuccess;

  // Crash, log, or emit UMA only if we're not simulating a failure for testing.
  if (!simulating_insert_failure) {
    if (base::ShouldRecordSubsampledMetric(0.01)) {
      UMA_HISTOGRAM_ENUMERATION("GPU.Graphite.InsertRecordingStatus",
                                InsertRecordingStatusUma(insert_status));
    }
    if (insert_status != skgpu::graphite::InsertStatus::kSuccess) {
      // skgpu::graphite::InsertStatus almost behaves like an enum class, but
      // not quite - it can't be static_cast to an int.
      LOG(ERROR) << "Graphite insertRecording failed with status "
                 << static_cast<int>(InsertRecordingStatusUma(insert_status));
    }
  }

  // kAsyncShaderCompilesFailed and kOutOfOrderRecording are unrecoverable
  // failures because they cause future recordings to be rendered incorrectly.
  // TODO(433845560): Check the kAddCommandsFailed failures.
  if (insert_status ==
      skgpu::graphite::InsertStatus::kAsyncShaderCompilesFailed) {
    // For kAsyncShaderCompilesFailed, we should also clear the disk shader
    // cache in case the error was due to a corrupted cached shader blob.
    GpuProcessShmCount::ScopedIncrement use_shader_cache(
        use_shader_cache_shm_count_);
    static crash_reporter::CrashKeyString<4096> insert_error_key(
        "graphite-insert-error");
    insert_error_key.Set(insert_status.message());
    CHECK(simulating_insert_failure);
  } else if (insert_status ==
             skgpu::graphite::InsertStatus::kOutOfOrderRecording) {
    if (mark_context_lost_callback_) {
      // TODO(crbug.com/478211694): assume the reason of out of order is OOM for
      // now.
      mark_context_lost_callback_.Run(error::kOutOfMemory);
    }
  }

  // All other failure modes are recoverable in the sense that future recordings
  // will be rendered correctly, so merely return a boolean here so that callers
  // can log the error.
  return insert_status == skgpu::graphite::InsertStatus::kSuccess;
}

void GraphiteSharedContext::submit(skgpu::graphite::SyncToCpu syncToCpu) {
  CHECK(SubmitImpl(syncToCpu));
}

bool GraphiteSharedContext::SubmitImpl(skgpu::graphite::SyncToCpu syncToCpu) {
  num_pending_recordings_ = 0;

  return graphite_context_->submit(syncToCpu);
}

void GraphiteSharedContext::submitAndFlushBackend(
    skgpu::graphite::SyncToCpu syncToCpu) {
  SubmitAndFlushBackendImpl(syncToCpu);
}

void GraphiteSharedContext::SubmitAndFlushBackendImpl(
    skgpu::graphite::SyncToCpu syncToCpu) {
  CHECK(SubmitImpl(syncToCpu));

  if (backend_flush_callback_) {
    backend_flush_callback_.Run();
  }
}

bool GraphiteSharedContext::hasUnfinishedGpuWork() const {
  return graphite_context_->hasUnfinishedGpuWork();
}

void GraphiteSharedContext::asyncRescaleAndReadPixels(
    const SkImage* src,
    const SkImageInfo& dstImageInfo,
    const SkIRect& srcRect,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  return graphite_context_->asyncRescaleAndReadPixels(
      src, dstImageInfo, srcRect, rescaleGamma, rescaleMode,
      &ReadPixelsCallback, new_callbackContext);
}

void GraphiteSharedContext::asyncRescaleAndReadPixels(
    const SkSurface* src,
    const SkImageInfo& dstImageInfo,
    const SkIRect& srcRect,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  return graphite_context_->asyncRescaleAndReadPixels(
      src, dstImageInfo, srcRect, rescaleGamma, rescaleMode,
      &ReadPixelsCallback, new_callbackContext);
}

bool GraphiteSharedContext::asyncRescaleAndReadPixelsAndSubmit(
    const SkImage* src,
    const SkImageInfo& dstImageInfo,
    const SkIRect& srcRect,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  graphite_context_->asyncRescaleAndReadPixels(
      src, dstImageInfo, srcRect, rescaleGamma, rescaleMode,
      &ReadPixelsCallback, new_callbackContext);

  return SubmitImpl(skgpu::graphite::SyncToCpu::kYes);
}

bool GraphiteSharedContext::asyncRescaleAndReadPixelsAndSubmit(
    const SkSurface* src,
    const SkImageInfo& dstImageInfo,
    const SkIRect& srcRect,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  graphite_context_->asyncRescaleAndReadPixels(
      src, dstImageInfo, srcRect, rescaleGamma, rescaleMode,
      &ReadPixelsCallback, new_callbackContext);

  return SubmitImpl(skgpu::graphite::SyncToCpu::kYes);
}

void GraphiteSharedContext::asyncRescaleAndReadPixelsYUV420(
    const SkImage* src,
    SkYUVColorSpace yuvColorSpace,
    sk_sp<SkColorSpace> dstColorSpace,
    const SkIRect& srcRect,
    const SkISize& dstSize,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  return graphite_context_->asyncRescaleAndReadPixelsYUV420(
      src, yuvColorSpace, dstColorSpace, srcRect, dstSize, rescaleGamma,
      rescaleMode, &ReadPixelsCallback, new_callbackContext);
}

void GraphiteSharedContext::asyncRescaleAndReadPixelsYUV420(
    const SkSurface* src,
    SkYUVColorSpace yuvColorSpace,
    sk_sp<SkColorSpace> dstColorSpace,
    const SkIRect& srcRect,
    const SkISize& dstSize,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  return graphite_context_->asyncRescaleAndReadPixelsYUV420(
      src, yuvColorSpace, dstColorSpace, srcRect, dstSize, rescaleGamma,
      rescaleMode, &ReadPixelsCallback, new_callbackContext);
}

void GraphiteSharedContext::asyncRescaleAndReadPixelsYUVA420(
    const SkImage* src,
    SkYUVColorSpace yuvColorSpace,
    sk_sp<SkColorSpace> dstColorSpace,
    const SkIRect& srcRect,
    const SkISize& dstSize,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  return graphite_context_->asyncRescaleAndReadPixelsYUVA420(
      src, yuvColorSpace, dstColorSpace, srcRect, dstSize, rescaleGamma,
      rescaleMode, &ReadPixelsCallback, new_callbackContext);
}

void GraphiteSharedContext::asyncRescaleAndReadPixelsYUVA420(
    const SkSurface* src,
    SkYUVColorSpace yuvColorSpace,
    sk_sp<SkColorSpace> dstColorSpace,
    const SkIRect& srcRect,
    const SkISize& dstSize,
    SkImage::RescaleGamma rescaleGamma,
    SkImage::RescaleMode rescaleMode,
    SkImageReadPixelsCallback callback,
    SkImage::ReadPixelsContext callbackContext) {
  auto* new_callbackContext =
      CreateAsyncReadContext(std::move(callback), callbackContext);

  return graphite_context_->asyncRescaleAndReadPixelsYUVA420(
      src, yuvColorSpace, dstColorSpace, srcRect, dstSize, rescaleGamma,
      rescaleMode, &ReadPixelsCallback, new_callbackContext);
}

void GraphiteSharedContext::checkAsyncWorkCompletion() {
  return graphite_context_->checkAsyncWorkCompletion();
}

void GraphiteSharedContext::deleteBackendTexture(
    const skgpu::graphite::BackendTexture& texture) {
  return graphite_context_->deleteBackendTexture(texture);
}

void GraphiteSharedContext::freeGpuResources() {
  return graphite_context_->freeGpuResources();
}

void GraphiteSharedContext::performDeferredCleanup(
    std::chrono::milliseconds msNotUsed) {
  return graphite_context_->performDeferredCleanup(msNotUsed);
}

size_t GraphiteSharedContext::currentBudgetedBytes() const {
  return graphite_context_->currentBudgetedBytes();
}

size_t GraphiteSharedContext::currentPurgeableBytes() const {
  return graphite_context_->currentPurgeableBytes();
}

size_t GraphiteSharedContext::maxBudgetedBytes() const {
  return graphite_context_->maxBudgetedBytes();
}

void GraphiteSharedContext::setMaxBudgetedBytes(size_t bytes) {
  return graphite_context_->setMaxBudgetedBytes(bytes);
}

void GraphiteSharedContext::dumpMemoryStatistics(
    SkTraceMemoryDump* traceMemoryDump) const {
  return graphite_context_->dumpMemoryStatistics(traceMemoryDump);
}

bool GraphiteSharedContext::isDeviceLost() const {
  return graphite_context_->isDeviceLost();
}

int GraphiteSharedContext::maxTextureSize() const {
  return graphite_context_->maxTextureSize();
}

bool GraphiteSharedContext::supportsProtectedContent() const {
  return graphite_context_->supportsProtectedContent();
}

skgpu::GpuStatsFlags GraphiteSharedContext::supportedGpuStats() const {
  return graphite_context_->supportedGpuStats();
}

}  // namespace gpu
