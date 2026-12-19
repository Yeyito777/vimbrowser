// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/speech/speech_synthesis_impl.h"

#include <utility>
#include <vector>

#include "mojo/public/cpp/bindings/remote.h"

namespace content {

SpeechSynthesisImpl::SpeechSynthesisImpl() = default;

SpeechSynthesisImpl::~SpeechSynthesisImpl() = default;

void SpeechSynthesisImpl::AddReceiver(
    mojo::PendingReceiver<blink::mojom::SpeechSynthesis> receiver) {
  receiver_set_.Add(this, std::move(receiver));
}

void SpeechSynthesisImpl::AddVoiceListObserver(
    mojo::PendingRemote<blink::mojom::SpeechSynthesisVoiceListObserver>
        pending_observer) {
  mojo::Remote<blink::mojom::SpeechSynthesisVoiceListObserver> observer(
      std::move(pending_observer));
  observer->OnSetVoiceList({});
}

void SpeechSynthesisImpl::Speak(
    blink::mojom::SpeechSynthesisUtterancePtr utterance,
    mojo::PendingRemote<blink::mojom::SpeechSynthesisClient> pending_client) {
  mojo::Remote<blink::mojom::SpeechSynthesisClient> client(
      std::move(pending_client));
  client->OnEncounteredSpeakingError();
}

void SpeechSynthesisImpl::Pause() {}

void SpeechSynthesisImpl::Resume() {}

void SpeechSynthesisImpl::Cancel() {}

}  // namespace content
