// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/predictors/paint_observer.h"

#include <map>
#include <memory>
#include <utility>

#include "chrome/browser/predictors/loading_predictor.h"
#include "chrome/browser/predictors/loading_predictor_factory.h"
#include "chrome/browser/predictors/page_prediction.h"
#include "chrome/browser/preloading/prefetch/no_state_prefetch/chrome_no_state_prefetch_contents_delegate.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/predictor_paint.mojom.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page.h"
#include "content/public/browser/page_user_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_frame_host_receiver_set.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "net/http/http_response_headers.h"
#include "third_party/blink/public/common/loader/lcp_critical_path_predictor_util.h"

namespace {

// A prerender owns its pending page until cancellation or activation. Once
// primary, the observer owns it through the next commit, even if the old
// RenderFrameHost is destroyed before the navigation callback runs.
struct PredictionSlot final : content::PageUserData<PredictionSlot> {
  explicit PredictionSlot(content::Page& page) : PageUserData(page) {}
  base::WeakPtr<PagePrediction> prediction;
  std::unique_ptr<PagePrediction> prerender;
  PAGE_USER_DATA_KEY_DECL();
};

PAGE_USER_DATA_KEY_IMPL(PredictionSlot);

struct FrameOffset final : content::DocumentUserData<FrameOffset> {
  FrameOffset(content::RenderFrameHost* frame, base::TimeDelta offset)
      : DocumentUserData(frame), offset(offset) {}
  const base::TimeDelta offset;
  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(FrameOffset);

class PaintObserver final : public content::WebContentsObserver,
                            public content::WebContentsUserData<PaintObserver>,
                            public chrome::mojom::PredictorPaint {
 public:
  explicit PaintObserver(content::WebContents* contents,
                         base::WeakPtr<predictors::LoadingPredictor> predictor)
      : WebContentsObserver(contents),
        WebContentsUserData(*contents),
        predictor_(std::move(predictor)),
        foreground_(contents->GetVisibility() != content::Visibility::HIDDEN),
        receivers_(contents, this) {}

  void Bind(
      content::RenderFrameHost* frame,
      mojo::PendingAssociatedReceiver<chrome::mojom::PredictorPaint> receiver) {
    receivers_.Bind(frame, std::move(receiver));
  }

 private:
  PagePrediction::Visibility VisibilityAtStart(
      content::NavigationHandle& navigation) {
    PagePrediction::Visibility visibility;
    visibility.foreground =
        foreground_ && !navigation.IsInPrerenderedMainFrame();
    visibility.preconnectable =
        visibility.foreground && predictor_ && !predictor_->WasShutdown() &&
        predictor_->resource_prefetch_predictor()->IsUrlPreconnectable(
            navigation.GetURL());
    return visibility;
  }

  void DidStartNavigation(content::NavigationHandle* navigation) override {
    if (navigation->IsInOutermostMainFrame() && !navigation->IsSameDocument() &&
        !navigation->IsPageActivation() &&
        navigation->GetURL().SchemeIsHTTPOrHTTPS()) {
      pending_.emplace(navigation->GetNavigationId(),
                       VisibilityAtStart(*navigation));
    }
  }

  void DidFinishNavigation(content::NavigationHandle* navigation) override {
    auto pending = pending_.extract(navigation->GetNavigationId());
    if (!navigation->HasCommitted() || navigation->IsSameDocument()) {
      return;
    }

    auto* frame = navigation->GetRenderFrameHost();
    auto& page = frame->GetPage();
    if (!navigation->IsInMainFrame()) {
      auto* slot = PredictionSlot::GetForPage(page);
      if (slot && slot->prediction &&
          navigation->NavigationStart() >=
              slot->prediction->navigation_start()) {
        FrameOffset::CreateForCurrentDocument(
            frame, navigation->NavigationStart() -
                       slot->prediction->navigation_start());
      }
      return;
    }
    if (navigation->IsInPrimaryMainFrame()) {
      Finish();
      if (navigation->IsPrerenderedPageActivation()) {
        auto* slot = PredictionSlot::GetForPage(page);
        if (slot && slot->prerender) {
          current_ = std::move(slot->prerender);
          current_->Activate(VisibilityAtStart(*navigation));
        }
        return;
      }
    } else if (!navigation->IsInPrerenderedMainFrame()) {
      return;
    }

    // BFCache entries were finalized on departure. No second training pass.
    if (pending.empty() || navigation->IsPageActivation() ||
        navigation->IsErrorPage() ||
        !navigation->GetURL().SchemeIsHTTPOrHTTPS() || !predictor_ ||
        predictor_->WasShutdown()) {
      return;
    }
    if (auto* headers = navigation->GetResponseHeaders()) {
      const int status = headers->response_code();
      if (status > 0 && (status < 200 || status >= 400)) {
        return;
      }
    }
    const auto& mime = page.GetContentsMimeType();
    if (mime != "text/html" && mime != "application/xhtml+xml") {
      return;
    }
    if (!blink::LcppEnabled() && !pending.mapped().preconnectable &&
        !navigation->IsInPrerenderedMainFrame()) {
      return;
    }

    auto prediction = std::make_unique<PagePrediction>(*navigation, predictor_,
                                                       pending.mapped());
    auto* slot = PredictionSlot::GetOrCreateForPage(page);
    if (!slot) {
      return;
    }
    slot->prediction = prediction->GetWeakPtr();
    if (navigation->IsInPrerenderedMainFrame()) {
      slot->prerender = std::move(prediction);
    } else {
      current_ = std::move(prediction);
    }
  }

  void OnVisibilityChanged(content::Visibility visibility) override {
    foreground_ = visibility == content::Visibility::VISIBLE;
    if (foreground_) {
      return;
    }
    auto now = base::TimeTicks::Now();
    if (current_) {
      current_->Hide(now);
    }
    for (auto& [id, state] : pending_) {
      if (state.first_hidden.is_null()) {
        state.first_hidden = now;
      }
    }
  }

  void Update(chrome::mojom::PredictorPaintTimingPtr timing) override {
    auto* frame = receivers_.GetCurrentTargetFrame();
    auto* slot = PredictionSlot::GetForPage(frame->GetPage());
    if (!slot || !slot->prediction) {
      return;
    }
    // Accept only finite frame-local durations and only for a document
    // whose navigation was observed by the browser.
    auto invalid = [](const std::optional<base::TimeDelta>& time) {
      return time && (time->is_negative() || time->is_inf());
    };
    if (invalid(timing->first_contentful) ||
        invalid(timing->first_meaningful) || invalid(timing->activation) ||
        invalid(timing->first_input_or_scroll) ||
        invalid(timing->largest_image) || invalid(timing->largest_text)) {
      return;
    }
    if (frame == frame->GetMainFrame()) {
      slot->prediction->Update(*timing, true, {});
    } else if (auto* offset = FrameOffset::GetForCurrentDocument(frame)) {
      slot->prediction->Update(*timing, false, offset->offset);
    }
  }

  void PrimaryMainFrameRenderProcessGone(base::TerminationStatus) override {
    Finish();
  }

  void WebContentsDestroyed() override { Finish(); }

  void Finish() {
    if (auto page = std::move(current_)) {
      page->Finalize();
    }
  }

  base::WeakPtr<predictors::LoadingPredictor> predictor_;
  bool foreground_;
  std::map<int64_t, PagePrediction::Visibility> pending_;
  std::unique_ptr<PagePrediction> current_;
  content::RenderFrameHostReceiverSet<chrome::mojom::PredictorPaint> receivers_;
  friend content::WebContentsUserData<PaintObserver>;
  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(PaintObserver);

}  // namespace

PagePrediction* PagePrediction::ForLcpp(content::Page& page) {
  auto* slot = PredictionSlot::GetForPage(page);
  if (!slot || !slot->prediction || !slot->prediction->commit_url_) {
    return nullptr;
  }
  return slot->prediction.get();
}

namespace predictors {

void ObservePaintForPrediction(content::WebContents* web_contents) {
  if (prerender::ChromeNoStatePrefetchContentsDelegate::FromWebContents(
          web_contents)) {
    return;
  }
  auto* predictor = LoadingPredictorFactory::GetForProfile(
      Profile::FromBrowserContext(web_contents->GetBrowserContext()));
  if (predictor) {
    PaintObserver::CreateForWebContents(web_contents, predictor->GetWeakPtr());
  }
}

void BindPredictorPaint(
    content::RenderFrameHost* frame,
    mojo::PendingAssociatedReceiver<chrome::mojom::PredictorPaint> receiver) {
  auto* contents = content::WebContents::FromRenderFrameHost(frame);
  if (contents) {
    if (auto* observer = PaintObserver::FromWebContents(contents)) {
      observer->Bind(frame, std::move(receiver));
    }
  }
}

}  // namespace predictors
