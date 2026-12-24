/*
 * Copyright (C) 2019 Google Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1.  Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 * 2.  Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in the
 *     documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "third_party/blink/renderer/platform/graphics/memory_managed_paint_recorder.h"

#include "base/types/optional_ref.h"

namespace blink {

MemoryManagedPaintRecorder::MemoryManagedPaintRecorder(gfx::Size size,
                                                       Client* client)
    : client_(client), size_(size), main_canvas_(size) {
  if (client_) {
    client_->InitializeForRecording(&main_canvas_);
  }
}

MemoryManagedPaintRecorder::~MemoryManagedPaintRecorder() = default;

void MemoryManagedPaintRecorder::SetClient(Client* client) {
  client_ = client;
}

void MemoryManagedPaintRecorder::DisableLineDrawingAsPaths() {
  main_canvas_.DisableLineDrawingAsPaths();
}

cc::PaintRecord MemoryManagedPaintRecorder::ReleaseMainRecording() {
  cc::PaintRecord record = main_canvas_.ReleaseAsRecord();
  // ReleaseAsRecord() clears the paint ops, so we need initialize the recording
  // for subsequent draw calls.
  if (client_) {
    client_->InitializeForRecording(&main_canvas_);
  }
  return record;
}

cc::PaintRecord MemoryManagedPaintRecorder::CopyMainRecording() {
  // CopyAsRecord() does not clear the paint ops, so we do not need to call
  // InitializeForRecording().
  return main_canvas_.CopyAsRecord();
}

void MemoryManagedPaintRecorder::DropDrawOps() {
  // If no draw calls have been recorded, we have nothing to skip. The recoding
  // could still contain matrix clip stack levels. As an optimization, we can
  // keep the recording untouched as there is no need to discard the matrix clip
  // stack just to rebuild it again.
  if (HasRecordedDrawOps()) {
    ReleaseMainRecording();
  }

  if (client_) {
    client_->RecordingCleared();
  }
}

void MemoryManagedPaintRecorder::RestartRecording() {
  ReleaseMainRecording();
  if (client_) {
    client_->RecordingCleared();
  }
}

}  // namespace blink
