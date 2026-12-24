// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/navigation_predictor/anchor_element_preloader.h"

#include "chrome/browser/predictors/loading_predictor.h"
#include "chrome/browser/predictors/loading_predictor_factory.h"
#include "chrome/browser/preloading/preloading_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/preloading.h"
#include "url/scheme_host_port.h"

AnchorElementPreloader::~AnchorElementPreloader() = default;

AnchorElementPreloader::AnchorElementPreloader(
    content::RenderFrameHost& render_frame_host)
    : render_frame_host_(render_frame_host) {}

void AnchorElementPreloader::MaybePreconnect(const GURL& target) {
  const url::SchemeHostPort scheme_host_port(target);

  if (prefetch::IsSomePreloadingEnabled(
          *Profile::FromBrowserContext(render_frame_host_->GetBrowserContext())
               ->GetPrefs()) != content::PreloadingEligibility::kEligible) {
    return;
  }

  auto* loading_predictor = predictors::LoadingPredictorFactory::GetForProfile(
      Profile::FromBrowserContext(render_frame_host_->GetBrowserContext()));
  if (!loading_predictor) {
    return;
  }

  if (!preconnected_targets_.insert(scheme_host_port).second) {
    // We've already preconnected to that origin.
    return;
  }

  net::SchemefulSite schemeful_site(target);
  auto network_anonymization_key =
      net::NetworkAnonymizationKey::CreateSameSite(schemeful_site);
  loading_predictor->PreconnectURLIfAllowed(target, /*allow_credentials=*/true,
                                            network_anonymization_key);
}
