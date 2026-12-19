// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_SPEECH_SPEECH_SYNTHESIS_IMPL_H_
#define CONTENT_BROWSER_SPEECH_SPEECH_SYNTHESIS_IMPL_H_

#include "mojo/public/cpp/bindings/receiver_set.h"
#include "third_party/blink/public/mojom/speech/speech_synthesis.mojom.h"

namespace content {

// vimbrowser: text-to-speech is not built. Back-end for the web speech
// synthesis API that reports no voices and fails every utterance, so pages
// see speechSynthesis with an empty voice list.
class SpeechSynthesisImpl : public blink::mojom::SpeechSynthesis {
 public:
  SpeechSynthesisImpl();
  ~SpeechSynthesisImpl() override;

  SpeechSynthesisImpl(const SpeechSynthesisImpl&) = delete;
  SpeechSynthesisImpl& operator=(const SpeechSynthesisImpl&) = delete;

  void AddReceiver(
      mojo::PendingReceiver<blink::mojom::SpeechSynthesis> receiver);

  // blink::mojom::SpeechSynthesis methods:
  void AddVoiceListObserver(
      mojo::PendingRemote<blink::mojom::SpeechSynthesisVoiceListObserver>
          observer) override;
  void Speak(
      blink::mojom::SpeechSynthesisUtterancePtr utterance,
      mojo::PendingRemote<blink::mojom::SpeechSynthesisClient> client) override;
  void Pause() override;
  void Resume() override;
  void Cancel() override;

 private:
  mojo::ReceiverSet<blink::mojom::SpeechSynthesis> receiver_set_;
};

}  // namespace content

#endif  // CONTENT_BROWSER_SPEECH_SPEECH_SYNTHESIS_IMPL_H_
