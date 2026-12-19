// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/media/webaudio/audio_context_manager_impl.h"

#include <utility>

#include "base/metrics/histogram_macros.h"
#include "base/time/default_tick_clock.h"
#include "content/browser/renderer_host/render_frame_host_impl.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"

namespace content {

void AudioContextManagerImpl::Create(
    RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<blink::mojom::AudioContextManager> receiver) {
  CHECK(render_frame_host);

  // The object is bound to the lifetime of |render_frame_host| and the mojo
  // connection. See DocumentService for details.
  new AudioContextManagerImpl(*render_frame_host, std::move(receiver));
}

AudioContextManagerImpl& AudioContextManagerImpl::CreateForTesting(
    RenderFrameHost& render_frame_host,
    mojo::PendingReceiver<blink::mojom::AudioContextManager> receiver) {
  return *new AudioContextManagerImpl(render_frame_host, std::move(receiver));
}

AudioContextManagerImpl::AudioContextManagerImpl(
    RenderFrameHost& render_frame_host,
    mojo::PendingReceiver<blink::mojom::AudioContextManager> receiver)
    : DocumentService(render_frame_host, std::move(receiver)) {}

AudioContextManagerImpl::~AudioContextManagerImpl() {
  UMA_HISTOGRAM_EXACT_LINEAR("WebAudio.AudioContext.ConcurrentAudioContexts",
                             max_concurrent_audio_contexts_,
                             /*exclusive_max=*/101);
}

void AudioContextManagerImpl::AudioContextAudiblePlaybackStarted(
    uint32_t audio_context_id) {
  if (!audible_context_ids_.insert(audio_context_id).second) {
    mojo::ReportBadMessage(
        "AudioContextAudiblePlaybackStarted() called more than once with the "
        "same audio_context_id");
    return;
  }

  static_cast<RenderFrameHostImpl&>(render_frame_host())
      .AudioContextPlaybackStarted(audio_context_id);
}

void AudioContextManagerImpl::AudioContextAudiblePlaybackStopped(
    uint32_t audio_context_id) {
  const auto removed = audible_context_ids_.erase(audio_context_id);
  DCHECK(removed);

  static_cast<RenderFrameHostImpl&>(render_frame_host())
      .AudioContextPlaybackStopped(audio_context_id);
}

void AudioContextManagerImpl::AudioContextCreated(uint32_t audio_context_id) {
  concurrent_audio_context_ids_.insert(audio_context_id);
  max_concurrent_audio_contexts_ = std::max(
      max_concurrent_audio_contexts_, concurrent_audio_context_ids_.size());
}

void AudioContextManagerImpl::AudioContextClosed(uint32_t audio_context_id) {
  concurrent_audio_context_ids_.erase(audio_context_id);
}

}  // namespace content
