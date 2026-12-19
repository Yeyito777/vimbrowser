// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_RENDERER_PREDICTOR_PAINT_OBSERVER_H_
#define CHROME_RENDERER_PREDICTOR_PAINT_OBSERVER_H_

#include "chrome/common/predictor_paint.mojom.h"
#include "content/public/renderer/render_frame_observer.h"
#include "mojo/public/cpp/bindings/associated_remote.h"

// Reports only changes that can affect the local loading predictor.
class PredictorPaintObserver final : public content::RenderFrameObserver {
 public:
  explicit PredictorPaintObserver(content::RenderFrame* frame);

 private:
  void OnDestruct() override;
  void DidCommitProvisionalLoad(ui::PageTransition transition) override;
  void DidChangePerformanceTiming() override;
  void WillDetach(blink::DetachReason reason) override;

  bool committed_ = false;
  chrome::mojom::PredictorPaintTiming last_;
  mojo::AssociatedRemote<chrome::mojom::PredictorPaint> remote_;
};

#endif  // CHROME_RENDERER_PREDICTOR_PAINT_OBSERVER_H_
