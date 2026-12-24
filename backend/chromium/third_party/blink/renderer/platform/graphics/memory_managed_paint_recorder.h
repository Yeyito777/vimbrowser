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

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_GRAPHICS_MEMORY_MANAGED_PAINT_RECORDER_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_GRAPHICS_MEMORY_MANAGED_PAINT_RECORDER_H_

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "third_party/blink/renderer/platform/graphics/memory_managed_paint_canvas.h"
#include "third_party/blink/renderer/platform/platform_export.h"

namespace blink {

class PLATFORM_EXPORT MemoryManagedPaintRecorder {
 public:
  class Client {
   public:
    virtual void InitializeForRecording(cc::PaintCanvas* canvas) const = 0;
    virtual void RecordingCleared() = 0;
  };

  // If specified, `client` is notified for events from this object. `client`
  // must outlive this `MemoryManagedPaintRecorder`.
  explicit MemoryManagedPaintRecorder(gfx::Size size, Client* client);
  ~MemoryManagedPaintRecorder();

  void SetClient(Client* client);

  // See comments around `RecordPaintCanvas::maybe_draw_lines_as_paths_` for
  // details.
  void DisableLineDrawingAsPaths();

  cc::PaintRecord ReleaseMainRecording();
  cc::PaintRecord CopyMainRecording();

  // Drop all the recorded draw ops. This is used when we are about to draw over
  // the whole canvas, masking away all previously recorded paint ops.
  void DropDrawOps();

  // Restarts the whole recording.
  void RestartRecording();

  bool HasRecordedDrawOps() const {
    return main_canvas_.HasRecordedDrawOps();
  }
  bool HasReleasableDrawOps() const {
    return main_canvas_.HasRecordedDrawOps();
  }
  size_t TotalOpCount() const {
    return main_canvas_.TotalOpCount();
  }
  size_t TotalOpBytesUsed() const {
    return main_canvas_.OpBytesUsed();
  }
  size_t ReleasableOpBytesUsed() const { return main_canvas_.OpBytesUsed(); }
  size_t ReleasableImageBytesUsed() const {
    return main_canvas_.ImageBytesUsed();
  }

  // Returns the `PaintCanvas` that accumulates draw commands.
  const MemoryManagedPaintCanvas& getRecordingCanvas() const {
    return main_canvas_;
  }
  MemoryManagedPaintCanvas& getRecordingCanvas() { return main_canvas_; }
  const MemoryManagedPaintCanvas& GetMainCanvas() const { return main_canvas_; }

 private:
  // Pointer to the client interested in events from this
  // `MemoryManagedPaintRecorder`. If `nullptr`, notifications are disabled.
  raw_ptr<Client> client_ = nullptr;

  const gfx::Size size_;

  MemoryManagedPaintCanvas main_canvas_;

};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_GRAPHICS_MEMORY_MANAGED_PAINT_RECORDER_H_
