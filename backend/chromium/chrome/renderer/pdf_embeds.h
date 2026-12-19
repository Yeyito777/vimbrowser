// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_RENDERER_PDF_EMBEDS_H_
#define CHROME_RENDERER_PDF_EMBEDS_H_

#include <memory>
#include <vector>

#include "base/unguessable_token.h"
#include "chrome/common/plugin.mojom.h"
#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "mojo/public/cpp/bindings/associated_receiver_set.h"
#include "v8/include/v8-forward.h"

namespace blink {
class WebElement;
}

namespace pdf {

// Created lazily in documents with PDF plugin elements. The only scriptable
// surface on an element is postMessage to its own isolated viewer.
class PdfEmbeds final : public content::RenderFrameObserver,
                        public content::RenderFrameObserverTracker<PdfEmbeds>,
                        public chrome::mojom::PdfEmbeds {
 public:
  static void Bind(
      content::RenderFrame* frame,
      mojo::PendingAssociatedReceiver<chrome::mojom::PdfEmbeds> receiver);
  static void Track(content::RenderFrame* frame,
                    const blink::WebElement& element,
                    const GURL& url);
  static v8::Local<v8::Object> GetScriptableObject(
      const blink::WebElement& element,
      v8::Isolate* isolate);

 private:
  class Embed;
  explicit PdfEmbeds(content::RenderFrame* frame);
  ~PdfEmbeds() override;
  static PdfEmbeds* GetOrCreate(content::RenderFrame* frame);
  void ReadyToCommitNavigation(blink::WebDocumentLoader*) override;
  void OnDestruct() override;
  void DidLoad(const base::UnguessableToken& document) override;
  void Destroy(const base::UnguessableToken& document) override;

  std::vector<std::unique_ptr<Embed>> embeds_;
  mojo::AssociatedReceiverSet<chrome::mojom::PdfEmbeds> receivers_;
};

}  // namespace pdf
#endif  // CHROME_RENDERER_PDF_EMBEDS_H_
