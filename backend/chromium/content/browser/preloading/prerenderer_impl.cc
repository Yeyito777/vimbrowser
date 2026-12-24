// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/preloading/prerenderer_impl.h"

#include <optional>

#include "base/feature_list.h"
#include "base/notreached.h"
#include "base/strings/stringprintf.h"
#include "base/unguessable_token.h"
#include "content/browser/devtools/devtools_instrumentation.h"
#include "content/browser/preloading/preloading.h"
#include "content/browser/preloading/preloading_attempt_impl.h"
#include "content/browser/preloading/preloading_data_impl.h"
#include "content/browser/preloading/preloading_trigger_type_impl.h"
#include "content/browser/renderer_host/render_frame_host_impl.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/content_browser_client.h"
#include "content/public/browser/preloading_trigger_type.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/common/content_client.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "third_party/blink/public/common/features.h"
#include "third_party/blink/public/mojom/use_counter/metrics/web_feature.mojom.h"
#include "url/origin.h"

namespace content {

namespace {

bool IsPrerenderAction(blink::mojom::SpeculationAction action) {
  return action == blink::mojom::SpeculationAction::kPrerender ||
         action == blink::mojom::SpeculationAction::kPrerenderUntilScript;
}

bool IsTargetBlank(const blink::mojom::SpeculationCandidate& candidate) {
  return candidate.target_browsing_context_name_hint ==
         blink::mojom::SpeculationTargetHint::kBlank;
}

bool IsSameSite(const GURL& target_url, const url::Origin& origin) {
  return target_url.GetScheme() == origin.scheme() &&
         net::registry_controlled_domains::SameDomainOrHost(
             target_url, origin,
             net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
}

}  // namespace

PrerendererImpl::PrerendererImpl(RenderFrameHost& render_frame_host)
    : WebContentsObserver(WebContents::FromRenderFrameHost(&render_frame_host)),
      render_frame_host_(render_frame_host) {
  DCHECK_CURRENTLY_ON(BrowserThread::UI);
}

PrerendererImpl::~PrerendererImpl() = default;

void PrerendererImpl::PrimaryPageChanged(Page& page) {
  attempted_.clear();
}

void PrerendererImpl::ProcessCandidatesForPrerender(
    const std::vector<blink::mojom::SpeculationCandidatePtr>& candidates) {
  // Only the first of the candidates with the same URL and target counts.
  std::set<AttemptKey> seen;
  for (const auto& candidate : candidates) {
    if (!IsPrerenderAction(candidate->action) ||
        !seen.emplace(candidate->url, IsTargetBlank(*candidate)).second) {
      continue;
    }
    // Immediate candidates are enacted by the same predictor that creates them.
    MaybePrerender(candidate,
                   GetPredictorForPreloadingTriggerType(
                       PreloadingTriggerTypeFromSpeculationInjectionType(
                           candidate->injection_type)));
  }
}

bool PrerendererImpl::MaybePrerender(
    const blink::mojom::SpeculationCandidatePtr& candidate,
    const PreloadingPredictor& enacting_predictor) {
  CHECK(IsPrerenderAction(candidate->action));

  auto& rfhi = static_cast<RenderFrameHostImpl&>(render_frame_host_.get());

  // Prerendering is not allowed in fenced frames.
  if (rfhi.IsNestedWithinFencedFrame()) {
    rfhi.AddMessageToConsole(
        blink::mojom::ConsoleMessageLevel::kWarning,
        "The SpeculationRules API does not support prerendering in fenced "
        "frames.");
    return false;
  }

  const bool is_target_blank = IsTargetBlank(*candidate);
  if (!attempted_.emplace(candidate->url, is_target_blank).second) {
    return false;
  }

  ContentBrowserClient* client = GetContentClient()->browser();
  client->LogWebFeatureForCurrentPage(
      &rfhi,
      candidate->action == blink::mojom::SpeculationAction::kPrerender
          ? blink::mojom::WebFeature::kSpeculationRulesPrerender
          : blink::mojom::WebFeature::kSpeculationRulesPrerenderUntilScript);
  if (candidate->form_submission) {
    client->LogWebFeatureForCurrentPage(
        &rfhi, blink::mojom::WebFeature::kPrerenderActivationByFormSubmission);
  }

  if (!IsSameSite(candidate->url, rfhi.GetLastCommittedOrigin())) {
    rfhi.AddMessageToConsole(
        blink::mojom::ConsoleMessageLevel::kWarning,
        base::StringPrintf(
            "The SpeculationRules API does not support cross-site prerender "
            "yet (initiator origin: %s, prerender origin: %s). "
            "https://crbug.com/1176054 tracks cross-site support.",
            rfhi.GetLastCommittedOrigin().Serialize().c_str(),
            url::Origin::Create(candidate->url).Serialize().c_str()));
  }

  if (is_target_blank) {
    client->LogWebFeatureForCurrentPage(
        &rfhi, blink::mojom::WebFeature::kSpeculationRulesTargetHintBlank);
  }

  WebContents* web_contents = WebContents::FromRenderFrameHost(&rfhi);
  WebContentsDelegate* delegate = web_contents->GetDelegate();
  if (!delegate) {
    return true;
  }

  const PreloadingTriggerType trigger_type =
      PreloadingTriggerTypeFromSpeculationInjectionType(
          candidate->injection_type);
  const bool disabled =
      !base::FeatureList::IsEnabled(blink::features::kPrerender2) ||
      delegate->IsPrerender2Supported(*web_contents, trigger_type) ==
          PreloadingEligibility::kPreloadingDisabled;
  const PreloadingEligibility eligibility =
      disabled ? PreloadingEligibility::kPreloadingDisabled
               : PreloadingEligibility::kPreloadingUnsupportedByWebContents;

  auto* attempt = static_cast<PreloadingAttemptImpl*>(
      PreloadingDataImpl::GetOrCreateForWebContents(web_contents)
          ->AddPreloadingAttempt(
              GetPredictorForPreloadingTriggerType(trigger_type),
              enacting_predictor,
              candidate->action == blink::mojom::SpeculationAction::kPrerender
                  ? PreloadingType::kPrerender
                  : PreloadingType::kPrerenderUntilScript,
              PreloadingData::GetSameURLMatcher(candidate->url),
              web_contents->GetPrimaryMainFrame()->GetPageUkmSourceId()));
  attempt->SetSpeculationEagerness(candidate->eagerness);
  attempt->SetEligibility(eligibility);

  if (const std::optional<base::UnguessableToken>& navigation_token =
          rfhi.GetDevToolsNavigationToken()) {
    devtools_instrumentation::DidUpdatePrerenderStatus(
        rfhi.GetFrameTreeNodeId(), *navigation_token, candidate->action,
        candidate->url, candidate->target_browsing_context_name_hint,
        /*preload_pipeline_id=*/base::UnguessableToken::Create(),
        eligibility);
  }
  return true;
}

}  // namespace content
