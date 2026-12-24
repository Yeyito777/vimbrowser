// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/webid/google_login_status_watcher.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "google_apis/gaia/gaia_auth_util.h"
#include "google_apis/gaia/gaia_constants.h"
#include "google_apis/gaia/gaia_urls.h"
#include "net/base/isolation_info.h"
#include "net/base/net_errors.h"
#include "net/cookies/cookie_change_dispatcher.h"
#include "net/cookies/site_for_cookies.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/origin.h"

namespace {

constexpr int kMaxAttempts = 8;
constexpr size_t kMaxResponseSize = 1024 * 1024;

constexpr net::BackoffEntry::Policy kBackoffPolicy = {
    .num_errors_to_ignore = 0,
    .initial_delay_ms = 1000,
    .multiply_factor = 3,
    .jitter_factor = 0.2,
    .maximum_backoff_ms = 15 * 60 * 1000,
    .entry_lifetime_ms = -1,
    .always_use_initial_delay = false,
};

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("gaia_auth_list_accounts", R"(
        semantics {
          sender: "Google login status"
          description:
            "Lists the accounts in the Google authentication cookies, to know "
            "whether federated sign-in (FedCM) can offer Google."
          trigger: "Google's sign-in cookie changes."
          data: "None."
          destination: GOOGLE_OWNED_SERVICE
        }
        policy {
          cookies_allowed: YES
          cookies_store: "user"
          setting: "This feature cannot be disabled in settings."
          policy_exception_justification: "Not implemented."
        })");

}  // namespace

GoogleLoginStatusWatcher::GoogleLoginStatusWatcher(
    content::BrowserContext& context,
    StatusCallback callback)
    : context_(context),
      callback_(std::move(callback)),
      backoff_(&kBackoffPolicy) {
  Listen();
}

GoogleLoginStatusWatcher::~GoogleLoginStatusWatcher() = default;

void GoogleLoginStatusWatcher::Listen() {
  receiver_.reset();
  context_->GetDefaultStoragePartition()
      ->GetCookieManagerForBrowserProcess()
      ->AddCookieChangeListener(GaiaUrls::GetInstance()->secure_google_url(),
                                /*name=*/std::nullopt,
                                receiver_.BindNewPipeAndPassRemote());
  // The network service may have crashed.
  receiver_.set_disconnect_handler(base::BindOnce(
      &GoogleLoginStatusWatcher::Listen, base::Unretained(this)));
}

void GoogleLoginStatusWatcher::OnCookieChange(
    const net::CookieChangeInfo& change) {
  // Any Google cookie that a page or the user deletes can end a session.
  if (change.cookie.Name() != GaiaConstants::kGaiaSigninCookieName &&
      change.cause != net::CookieChangeCause::EXPLICIT) {
    return;
  }
  if (request_pending_) {
    changed_during_request_ = true;
  } else {
    StartRequest();
  }
}

void GoogleLoginStatusWatcher::StartRequest() {
  request_pending_ = true;
  changed_during_request_ = false;
  malformed_response_ = false;
  attempts_ = 0;
  Fetch();
}

void GoogleLoginStatusWatcher::Fetch() {
  std::string source = GaiaConstants::kChromeSource;
  if (malformed_response_) {
    source += GaiaConstants::kUnexpectedServiceResponse;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GaiaUrls::GetInstance()->ListAccountsURLWithSource(source);
  CHECK(gaia::HasGaiaSchemeHostPort(request->url));
  request->method = "POST";
  request->headers.SetHeader("Origin", "https://www.google.com");
  request->credentials_mode = network::mojom::CredentialsMode::kInclude;
  const url::Origin& origin = GaiaUrls::GetInstance()->gaia_origin();
  request->site_for_cookies = net::SiteForCookies::FromOrigin(origin);
  request->trusted_params = network::ResourceRequest::TrustedParams();
  request->trusted_params->isolation_info =
      net::IsolationInfo::CreateForInternalRequest(origin);

  loader_ = network::SimpleURLLoader::Create(std::move(request),
                                             kTrafficAnnotation);
  loader_->AttachStringForUpload(" ", "application/x-www-form-urlencoded");
  loader_->SetRetryOptions(3, network::SimpleURLLoader::RETRY_ON_NETWORK_CHANGE);
  loader_->DownloadToString(
      context_->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&GoogleLoginStatusWatcher::OnResponse,
                     base::Unretained(this)),
      kMaxResponseSize);
}

void GoogleLoginStatusWatcher::OnResponse(std::optional<std::string> body) {
  loader_.reset();
  ++attempts_;

  // Without an answer, keep the status that is known.
  if (!body) {
    if (attempts_ < kMaxAttempts) {
      RetryLater();
    } else {
      Finish();
    }
    return;
  }

  std::vector<gaia::ListedAccount> accounts;
  if (!gaia::ParseBinaryListAccountsData(*body, &accounts)) {
    accounts.clear();
    if (!malformed_response_) {
      malformed_response_ = true;
      RetryLater();
      return;
    }
  }
  backoff_.InformOfRequest(true);
  callback_.Run(std::ranges::any_of(accounts, [](const auto& account) {
    return account.valid && !account.signed_out;
  }));
  Finish();
}

void GoogleLoginStatusWatcher::RetryLater() {
  backoff_.InformOfRequest(false);
  retry_timer_.Start(FROM_HERE, backoff_.GetTimeUntilRelease(), this,
                     &GoogleLoginStatusWatcher::Fetch);
}

void GoogleLoginStatusWatcher::Finish() {
  request_pending_ = false;
  if (changed_during_request_) {
    StartRequest();
  }
}
