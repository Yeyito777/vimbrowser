// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/webapps/browser/installable/installable_evaluator.h"

#include <algorithm>

#include "base/feature_list.h"
#include "base/strings/string_util.h"
#include "components/security_state/content/security_state_tab_helper.h"
#include "components/security_state/core/security_state.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "net/base/url_util.h"
#include "services/network/public/cpp/is_potentially_trustworthy.h"
#include "third_party/blink/public/common/manifest/manifest_icon_selector.h"
#include "third_party/blink/public/common/manifest/manifest_util.h"
#include "url/origin.h"

namespace webapps {

namespace {

using IconPurpose = blink::mojom::ManifestImageResource_Purpose;

// This constant is the icon size on Android (48dp) multiplied by the scale
// factor of a Nexus 5 device (3x). It is the currently advertised minimum icon
// size for triggering banners.
const int kMinimumPrimaryIconSizeInPx = 144;

bool HasValidStartUrl(const blink::mojom::Manifest& manifest) {
  // Since the id is generated from the start_url, either both are valid or both
  // are invalid. If has_valid_specified_start_url is specified, then the
  // start_url must be valid.
  CHECK((!manifest.start_url.is_valid() && !manifest.id.is_valid() &&
         !manifest.has_valid_specified_start_url) ||
        (manifest.start_url.is_valid() && manifest.id.is_valid()));
  return manifest.has_valid_specified_start_url;
}

bool HasValidName(const blink::mojom::Manifest& manifest) {
  return (manifest.name && !manifest.name->empty()) ||
         (manifest.short_name && !manifest.short_name->empty());
}

// Returns whether |manifest| specifies a supported icon that has
// IconPurpose::ANY, with size >= kMinimumPrimaryIconSizeInPx (or size "any").
bool DoesManifestContainRequiredIcon(const blink::mojom::Manifest& manifest) {
  blink::ManifestIconSelectorParams params;
  params.purpose = IconPurpose::ANY;
  params.minimum_icon_size_in_px =
      InstallableEvaluator::GetMinimumIconSizeInPx();
  params.maximum_icon_size_in_px = InstallableEvaluator::kMaximumIconSizeInPx;
  params.max_width_to_height_ratio = std::numeric_limits<float>::max();
  params.limited_image_types_for_installable_icon = true;
  return blink::ManifestIconSelector::FindBestMatchingIcon(manifest.icons,
                                                           params)
      .has_value();
}

bool IsInstallableDisplayMode(blink::mojom::DisplayMode display_mode) {
  // Note: The 'enabling' of these display modes is checked in the
  // manifest_parser.cc, as that contains checks for origin trials etc.
  return display_mode == blink::mojom::DisplayMode::kStandalone ||
         display_mode == blink::mojom::DisplayMode::kFullscreen ||
         display_mode == blink::mojom::DisplayMode::kMinimalUi ||
         display_mode == blink::mojom::DisplayMode::kWindowControlsOverlay ||
         display_mode == blink::mojom::DisplayMode::kUnframed ||
         display_mode == blink::mojom::DisplayMode::kTabbed;
}

InstallableStatusCode GetDisplayError(const blink::mojom::Manifest& manifest) {
  blink::mojom::DisplayMode display_mode_to_evaluate = manifest.display;
  InstallableStatusCode error_type_if_invalid =
      InstallableStatusCode::MANIFEST_DISPLAY_NOT_SUPPORTED;

  // Unsupported values are ignored when we parse the manifest, and
  // consequently aren't in the manifest.display_override array.
  // If this array is not empty, the first value will "win", so validate
  // this value is installable.
  if (!manifest.display_override.empty()) {
    display_mode_to_evaluate = manifest.display_override[0].display();
    error_type_if_invalid =
        InstallableStatusCode::MANIFEST_DISPLAY_OVERRIDE_NOT_SUPPORTED;
  }

  if (!IsInstallableDisplayMode(display_mode_to_evaluate)) {
    return error_type_if_invalid;
  }
  return InstallableStatusCode::NO_ERROR_DETECTED;
}

}  // namespace

InstallableEvaluator::InstallableEvaluator(content::WebContents* web_contents,
                                           const InstallablePageData& data,
                                           InstallableCriteria criteria)
    : web_contents_(web_contents->GetWeakPtr()),
      page_data_(data),
      criteria_(criteria) {}

InstallableEvaluator::~InstallableEvaluator() = default;

// static
int InstallableEvaluator::GetMinimumIconSizeInPx() {
  return kMinimumPrimaryIconSizeInPx;
}

std::vector<InstallableStatusCode> InstallableEvaluator::CheckInstallability()
    const {
  CHECK(blink::IsEmptyManifest(page_data_->GetManifest()) ||
        (page_data_->GetManifest().start_url.is_valid() &&
         page_data_->GetManifest().scope.is_valid() &&
         page_data_->GetManifest().id.is_valid()));

  std::vector<InstallableStatusCode> errors;
  if (criteria_ == InstallableCriteria::kDoNotCheck) {
    return errors;
  }

  const blink::mojom::Manifest& manifest = page_data_->GetManifest();
  // This occurs when there is an error parsing the manifest, a network issue,
  // or a CORS / opaque origin issue.
  if (blink::IsEmptyManifest(manifest)) {
    errors.push_back(InstallableStatusCode::MANIFEST_PARSING_OR_NETWORK_ERROR);
    return errors;
  }
  if (page_data_->manifest_url().is_empty()) {
    errors.push_back(InstallableStatusCode::NO_MANIFEST);
    return errors;
  }

  if (!HasValidStartUrl(manifest)) {
    errors.push_back(InstallableStatusCode::START_URL_NOT_VALID);
  }

  if (!HasValidName(manifest)) {
    errors.push_back(
        InstallableStatusCode::MANIFEST_MISSING_NAME_OR_SHORT_NAME);
  }

  InstallableStatusCode display_error = GetDisplayError(manifest);
  if (display_error != InstallableStatusCode::NO_ERROR_DETECTED) {
    errors.push_back(display_error);
  }

  if (!DoesManifestContainRequiredIcon(manifest)) {
    errors.push_back(InstallableStatusCode::MANIFEST_MISSING_SUITABLE_ICON);
  }

  return errors;
}

std::vector<InstallableStatusCode> InstallableEvaluator::CheckEligibility(
    content::WebContents* web_contents) const {
  std::vector<InstallableStatusCode> errors;
  if (web_contents->GetBrowserContext()->IsOffTheRecord()) {
    // TODO(http://crbug.com/452122299): Have this not fail if the we are in
    // CrOS + guest mode (either by not adding this error, or filtering it out
    // later).
    errors.push_back(InstallableStatusCode::IN_INCOGNITO);
  }
  if (!IsContentSecure(web_contents)) {
    errors.push_back(InstallableStatusCode::NOT_FROM_SECURE_ORIGIN);
  }
  return errors;
}

// static
bool InstallableEvaluator::IsContentSecure(content::WebContents* web_contents) {
  if (!web_contents) {
    return false;
  }

  // chrome:// URLs are considered secure.
  const GURL& url = web_contents->GetLastCommittedURL();
  if (url.GetScheme() == content::kChromeUIScheme) {
    return true;
  }

  // chrome-untrusted:// URLs are shipped with Chrome, so they are considered
  // secure in this context.
  if (url.GetScheme() == content::kChromeUIUntrustedScheme) {
    return true;
  }

  if (IsOriginConsideredSecure(url)) {
    return true;
  }

  auto* state = SecurityStateTabHelper::FromWebContents(web_contents);
  return state &&
         security_state::IsSslCertificateValid(state->GetSecurityLevel());
}

// static
bool InstallableEvaluator::IsOriginConsideredSecure(const GURL& url) {
  return net::IsLocalhost(url) ||
         network::SecureOriginAllowlist::GetInstance().IsOriginAllowlisted(
             url::Origin::Create(url));
}

}  // namespace webapps
