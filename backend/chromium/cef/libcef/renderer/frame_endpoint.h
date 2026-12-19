// Copyright 2026 The vimbrowser Authors. All rights reserved.

#ifndef CEF_LIBCEF_RENDERER_FRAME_ENDPOINT_H_
#define CEF_LIBCEF_RENDERER_FRAME_ENDPOINT_H_
#pragma once

#include "cef/libcef/common/mojom/cef.mojom.h"
#include "content/public/renderer/render_frame_observer.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"

namespace content {
class RenderFrame;
}

// Only a frame with an active shell request needs an endpoint. Blink owns
// the document, and content owns the frame and its navigation lifecycle.
class CefFrameEndpoint final : public content::RenderFrameObserver,
                               public cef::mojom::RenderFrame {
 public:
  static void Register(content::RenderFrame* frame);

 private:
  using Receiver = mojo::PendingAssociatedReceiver<cef::mojom::RenderFrame>;
  CefFrameEndpoint(content::RenderFrame* frame, Receiver receiver);
  ~CefFrameEndpoint() override;

  void OnDestruct() override;
  void ReadDocument(cef::mojom::DocumentFormat format,
                    ReadDocumentCallback callback) override;
  void EvaluateForVimbrowser(const blink::DocumentToken& document,
                             base::TimeTicks deadline,
                             const std::string& source,
                             EvaluateForVimbrowserCallback callback) override;
  void SendJavaScript(const std::u16string& code,
                      const std::string& url,
                      int32_t start_line) override;
  void LoadRequest(cef::mojom::RequestParamsPtr params) override;
  void MoveOrResizeStarted() override;

  mojo::AssociatedReceiver<cef::mojom::RenderFrame> receiver_;
};

#endif  // CEF_LIBCEF_RENDERER_FRAME_ENDPOINT_H_
