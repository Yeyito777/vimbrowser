// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_PRELOADING_PRERENDERER_IMPL_H_
#define CONTENT_BROWSER_PRELOADING_PRERENDERER_IMPL_H_

#include <set>
#include <utility>
#include <vector>

#include "base/memory/raw_ref.h"
#include "content/browser/preloading/preloading_confidence.h"
#include "content/common/content_export.h"
#include "content/public/browser/preloading.h"
#include "content/public/browser/web_contents_observer.h"
#include "third_party/blink/public/mojom/speculation_rules/speculation_rules.mojom.h"
#include "url/gurl.h"

namespace content {

class RenderFrameHost;

// Answers the prerender candidates of a document's speculation rules. This
// browser doesn't prerender: every attempt is refused, and the refusal is
// reported to DevTools once per URL and target.
class CONTENT_EXPORT PrerendererImpl : public WebContentsObserver {
 public:
  explicit PrerendererImpl(RenderFrameHost& render_frame_host);
  ~PrerendererImpl() override;

  // WebContentsObserver implementation:
  void PrimaryPageChanged(Page& page) override;

  // Handles the prerender candidates among `candidates`, in order.
  void ProcessCandidatesForPrerender(
      const std::vector<blink::mojom::SpeculationCandidatePtr>& candidates);

  // Returns true if `candidate` counts as handled, in which case the caller
  // doesn't try a less eager action (prefetch or preconnect) for it.
  bool MaybePrerender(const blink::mojom::SpeculationCandidatePtr& candidate,
                      const PreloadingPredictor& enacting_predictor);

 private:
  // The URL, and whether the rule's target hint is "_blank".
  using AttemptKey = std::pair<GURL, bool>;

  std::set<AttemptKey> attempted_;

  // PreloadingDecider, a DocumentUserData, owns `this`.
  const raw_ref<RenderFrameHost> render_frame_host_;
};

}  // namespace content

#endif  // CONTENT_BROWSER_PRELOADING_PRERENDERER_IMPL_H_
