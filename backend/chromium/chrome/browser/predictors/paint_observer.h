// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PREDICTORS_PAINT_OBSERVER_H_
#define CHROME_BROWSER_PREDICTORS_PAINT_OBSERVER_H_

#include "chrome/common/predictor_paint.mojom-forward.h"
#include "mojo/public/cpp/bindings/pending_associated_receiver.h"

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace predictors {

void ObservePaintForPrediction(content::WebContents* web_contents);

void BindPredictorPaint(
    content::RenderFrameHost* frame,
    mojo::PendingAssociatedReceiver<chrome::mojom::PredictorPaint> receiver);

}  // namespace predictors

#endif  // CHROME_BROWSER_PREDICTORS_PAINT_OBSERVER_H_
