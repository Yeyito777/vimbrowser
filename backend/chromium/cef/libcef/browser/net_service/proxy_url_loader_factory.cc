// Copyright (c) 2019 The Chromium Embedded Framework Authors. Portions
// Copyright (c) 2018 The Chromium Authors. All rights reserved. Use of this
// source code is governed by a BSD-style license that can be found in the
// LICENSE file.

#include "cef/libcef/browser/net_service/proxy_url_loader_factory.h"

#include <map>
#include <memory>
#include <tuple>

#include "base/command_line.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/cef_switches.h"
#include "cef/libcef/common/net/scheme_registration.h"
#include "cef/libcef/common/net_service/net_service_util.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/referrer.h"
#include "mojo/public/cpp/base/big_buffer.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "net/http/http_response_headers.h"
#include "net/url_request/redirect_info.h"
#include "net/url_request/redirect_util.h"
#include "net/url_request/url_request.h"
#include "services/network/public/cpp/cors/cors.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/mojom/early_hints.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/common/loader/referrer_utils.h"

namespace net_service {

namespace {

//==============================
// ContextIdManager
//==============================

// Manages the mapping from BrowserContext* to ContextId. All methods must be
// called on the UI thread. This class ensures that:
// 1. Each BrowserContext gets a unique, never-reused ID
// 2. IDs are invalidated when a BrowserContext is destroyed
// 3. No raw BrowserContext pointers are passed to the IO thread
class ContextIdManager {
 public:
  ContextIdManager(const ContextIdManager&) = delete;
  ContextIdManager& operator=(const ContextIdManager&) = delete;

  static ContextIdManager& GetInstance() {
    static base::NoDestructor<ContextIdManager> instance;
    return *instance;
  }

  // Gets or creates a ContextId for the given BrowserContext.
  ContextId GetContextId(content::BrowserContext* browser_context) {
    CEF_REQUIRE_UIT();
    DCHECK(browser_context);

    // Perform insertion or lookup as a single operation.
    auto [it, inserted] = context_to_id_.try_emplace(browser_context, next_id_);
    if (inserted) {
      ++next_id_;
    }
    return it->second;
  }

  // Invalidates the ContextId for the given BrowserContext and returns
  // the ID that was associated with it (or kInvalidContextId if none).
  ContextId InvalidateContextId(content::BrowserContext* browser_context) {
    CEF_REQUIRE_UIT();
    DCHECK(browser_context);

    auto it = context_to_id_.find(browser_context);
    if (it != context_to_id_.end()) {
      ContextId id = it->second;
      context_to_id_.erase(it);
      return id;
    }
    return kInvalidContextId;
  }

 private:
  friend class base::NoDestructor<ContextIdManager>;

  ContextIdManager() = default;
  ~ContextIdManager() = default;

  ContextId next_id_ = 1;
  std::map<raw_ptr<content::BrowserContext>, ContextId> context_to_id_;
};

// Global map to track proxies per ContextId.
// Access only on the IO thread.
using ProxyMap = std::map<ContextId,
                          std::set<std::unique_ptr<ProxyURLLoaderFactory>,
                                   base::UniquePtrComparator>>;

ProxyMap& GetProxyMap() {
  CEF_REQUIRE_IOT();
  static base::NoDestructor<ProxyMap> proxy_map;
  return *proxy_map;
}

void AddProxyToMap(ContextId context_id,
                   std::unique_ptr<ProxyURLLoaderFactory> proxy) {
  CEF_REQUIRE_IOT();
  if (context_id == kInvalidContextId) {
    // Context was invalidated before we could add the proxy.
    // unique_ptr will delete proxy when it goes out of scope.
    return;
  }
  GetProxyMap()[context_id].insert(std::move(proxy));
}

void RemoveProxyFromMap(ContextId context_id, ProxyURLLoaderFactory* proxy) {
  CEF_REQUIRE_IOT();
  DCHECK_NE(context_id, kInvalidContextId);
  auto& proxy_map = GetProxyMap();
  auto it = proxy_map.find(context_id);
  if (it != proxy_map.end()) {
    auto& proxies = it->second;
    auto proxy_it = proxies.find(proxy);
    if (proxy_it != proxies.end()) {
      proxies.erase(proxy_it);
      if (proxies.empty()) {
        proxy_map.erase(it);
      }
    }
  }
}

bool DisableRequestHandlingForTesting() {
  static bool disabled([]() -> bool {
    return base::CommandLine::ForCurrentProcess()->HasSwitch(
        switches::kDisableRequestHandlingForTesting);
  }());
  return disabled;
}

// Match logic in devtools_url_loader_interceptor.cc
// InterceptionJob::CalculateResponseTainting.
network::mojom::FetchResponseType CalculateResponseTainting(
    bool should_check_cors,
    network::mojom::RequestMode mode,
    bool tainted_origin) {
  if (should_check_cors) {
    return network::mojom::FetchResponseType::kCors;
  }
  if (mode == network::mojom::RequestMode::kNoCors && tainted_origin) {
    return network::mojom::FetchResponseType::kOpaque;
  }
  return network::mojom::FetchResponseType::kBasic;
}

}  // namespace

void ClearProxiesForContextId(ContextId context_id) {
  CEF_REQUIRE_IOT();
  if (context_id == kInvalidContextId) {
    return;
  }
  auto& proxy_map = GetProxyMap();
  auto it = proxy_map.find(context_id);
  if (it != proxy_map.end()) {
    // Reset disconnect callbacks before destroying the proxies to prevent
    // them from trying to remove themselves from the map during destruction.
    auto& proxies = it->second;
    for (const auto& proxy : proxies) {
      proxy->SetDisconnectCallback(base::DoNothing());
    }
    // Clear the set, which will delete all proxies for this context.
    proxy_map.erase(it);
  }
}

// CORS preflight requests are handled in the network process, so we just need
// to continue all of the callbacks and then delete ourself.
class CorsPreflightRequest : public network::mojom::TrustedHeaderClient {
 public:
  explicit CorsPreflightRequest(
      mojo::PendingReceiver<network::mojom::TrustedHeaderClient> receiver)
      : weak_factory_(this) {
    header_client_receiver_.Bind(std::move(receiver));

    header_client_receiver_.set_disconnect_handler(base::BindOnce(
        &CorsPreflightRequest::OnDestroy, weak_factory_.GetWeakPtr()));
  }

  CorsPreflightRequest(const CorsPreflightRequest&) = delete;
  CorsPreflightRequest& operator=(const CorsPreflightRequest&) = delete;

  // mojom::TrustedHeaderClient methods:
  void OnBeforeSendHeaders(const net::HttpRequestHeaders& headers,
                           OnBeforeSendHeadersCallback callback) override {
    std::move(callback).Run(net::OK, headers);
  }

  void OnHeadersReceived(const std::string& headers,
                         const net::IPEndPoint& remote_endpoint,
                         const std::optional<net::SSLInfo>& ssl_info,
                         OnHeadersReceivedCallback callback) override {
    std::move(callback).Run(net::OK, headers, /*redirect_url=*/GURL());
    OnDestroy();
  }

 private:
  void OnDestroy() { delete this; }

  mojo::Receiver<network::mojom::TrustedHeaderClient> header_client_receiver_{
      this};

  base::WeakPtrFactory<CorsPreflightRequest> weak_factory_;
};

//==============================
// InterceptedRequest
//=============================

// Handles intercepted, in-progress requests/responses, so that they can be
// controlled and modified accordingly.
class InterceptedRequest : public network::mojom::URLLoader,
                           public network::mojom::URLLoaderClient,
                           public network::mojom::TrustedHeaderClient {
 public:
  InterceptedRequest(
      ProxyURLLoaderFactory* factory,
      int32_t id,
      uint32_t options,
      const network::ResourceRequest& request,
      const net::MutableNetworkTrafficAnnotationTag& traffic_annotation,
      mojo::PendingReceiver<network::mojom::URLLoader> loader_receiver,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client);

  InterceptedRequest(const InterceptedRequest&) = delete;
  InterceptedRequest& operator=(const InterceptedRequest&) = delete;

  ~InterceptedRequest() override;

  // Start the request. This happens on initial start and after redirect.
  void Restart();

  // Called from ProxyURLLoaderFactory::OnLoaderCreated.
  void OnLoaderCreated(
      mojo::PendingReceiver<network::mojom::TrustedHeaderClient> receiver);

  // mojom::TrustedHeaderClient methods:
  void OnBeforeSendHeaders(const net::HttpRequestHeaders& headers,
                           OnBeforeSendHeadersCallback callback) override;
  void OnHeadersReceived(const std::string& headers,
                         const net::IPEndPoint& remote_endpoint,
                         const std::optional<net::SSLInfo>& ssl_info,
                         OnHeadersReceivedCallback callback) override;

  // mojom::URLLoaderClient methods:
  void OnReceiveEarlyHints(network::mojom::EarlyHintsPtr early_hints) override;
  void OnReceiveResponse(
      network::mojom::URLResponseHeadPtr head,
      mojo::ScopedDataPipeConsumerHandle body,
      std::optional<mojo_base::BigBuffer> cached_metadata) override;
  void OnReceiveRedirect(const net::RedirectInfo& redirect_info,
                         network::mojom::URLResponseHeadPtr head) override;
  void OnUploadProgress(int64_t current_position,
                        int64_t total_size,
                        OnUploadProgressCallback callback) override;
  void OnTransferSizeUpdated(int32_t transfer_size_diff) override;
  void OnComplete(const network::URLLoaderCompletionStatus& status) override;

  // mojom::URLLoader methods:
  void FollowRedirect(
      const std::vector<std::string>& removed_headers,
      const net::HttpRequestHeaders& modified_headers,
      const net::HttpRequestHeaders& modified_cors_exempt_headers,
      const std::optional<GURL>& new_url) override;
  void SetPriority(net::RequestPriority priority,
                   int32_t intra_priority_value) override;

  int32_t id() const { return id_; }

 private:
  void BeforeRequestReceived(bool has_handler, bool cancel_with_unknown_scheme);

  void KeepTimingAllowFailure(network::mojom::URLResponseHead& head);

  // Tells the request handler about response headers.
  void OnResponseHeaders(const net::HttpResponseHeaders* headers,
                         const net::RedirectInfo* redirect_info);

  void OnDestroy();

  // This is called when the original URLLoaderClient has a connection error.
  void OnURLLoaderClientError();

  // This is called when the original URLLoader disconnects.
  void OnURLLoaderDisconnect();

  // Call OnComplete on |target_client_|. If |wait_for_disconnect| is true then
  // this object will wait for |proxied_loader_receiver_| to disconnect before
  // destructing.
  void CallOnComplete(const network::URLLoaderCompletionStatus& status,
                      bool wait_for_disconnect);

  void SendErrorAndCompleteImmediately(int error_code);
  void SendErrorStatusAndCompleteImmediately(
      const network::URLLoaderCompletionStatus& status);

  void OnUploadProgressACK();

  const raw_ptr<ProxyURLLoaderFactory> factory_;
  const int32_t id_;
  const uint32_t options_;
  int redirect_limit_ = net::URLRequest::kMaxRedirects;
  bool redirect_in_progress_ = false;
  bool timing_allow_failed_ = false;

  network::URLLoaderCompletionStatus status_;
  bool loader_disconnected_ = false;
  bool completed_ = false;

  // Used for rate limiting OnUploadProgress callbacks.
  bool waiting_for_upload_progress_ack_ = false;

  network::ResourceRequest request_;
  scoped_refptr<net::HttpResponseHeaders> current_headers_;
  GURL original_url_;
  const net::MutableNetworkTrafficAnnotationTag traffic_annotation_;
  std::optional<network::mojom::CredentialsMode> original_crendentials_mode_;

  mojo::Receiver<network::mojom::URLLoader> proxied_loader_receiver_;
  mojo::Remote<network::mojom::URLLoaderClient> target_client_;

  mojo::Receiver<network::mojom::URLLoaderClient> proxied_client_receiver_{
      this};
  mojo::Remote<network::mojom::URLLoader> target_loader_;

  bool current_request_uses_header_client_ = false;
  mojo::Receiver<network::mojom::TrustedHeaderClient> header_client_receiver_{
      this};

  base::WeakPtrFactory<InterceptedRequest> weak_factory_;
};

InterceptedRequest::InterceptedRequest(
    ProxyURLLoaderFactory* factory,
    int32_t id,
    uint32_t options,
    const network::ResourceRequest& request,
    const net::MutableNetworkTrafficAnnotationTag& traffic_annotation,
    mojo::PendingReceiver<network::mojom::URLLoader> loader_receiver,
    mojo::PendingRemote<network::mojom::URLLoaderClient> client)
    : factory_(factory),
      id_(id),
      options_(options),
      request_(request),
      traffic_annotation_(traffic_annotation),
      proxied_loader_receiver_(this, std::move(loader_receiver)),
      target_client_(std::move(client)),
      weak_factory_(this) {
  status_ = network::URLLoaderCompletionStatus(net::OK);

  // If there is a client error, clean up the request.
  target_client_.set_disconnect_handler(base::BindOnce(
      &InterceptedRequest::OnURLLoaderClientError, base::Unretained(this)));
  proxied_loader_receiver_.set_disconnect_handler(base::BindOnce(
      &InterceptedRequest::OnURLLoaderDisconnect, base::Unretained(this)));
}

InterceptedRequest::~InterceptedRequest() = default;

void InterceptedRequest::Restart() {
  if (proxied_client_receiver_.is_bound()) {
    proxied_client_receiver_.reset();
    target_loader_.reset();
  }

  if (header_client_receiver_.is_bound()) {
    std::ignore = header_client_receiver_.Unbind();
  }

  current_request_uses_header_client_ = false;

  const bool is_cross_origin =
      request_.request_initiator &&
      !request_.request_initiator->IsSameOriginWith(request_.url);
  const bool is_cors_enabled_scheme =
      scheme::IsCorsEnabledScheme(request_.url.scheme());

  // Match logic in network::cors::ShouldCheckCors.
  bool should_check_cors =
      is_cross_origin &&
      request_.mode != network::mojom::RequestMode::kNavigate &&
      request_.mode != network::mojom::RequestMode::kNoCors;

  if (should_check_cors && !is_cors_enabled_scheme) {
    // Fail requests if a CORS check is required and the scheme is not CORS
    // enabled. This matches the error condition that would be generated by
    // CorsURLLoader::StartRequest in the network process.
    SendErrorStatusAndCompleteImmediately(
        network::URLLoaderCompletionStatus(network::CorsErrorStatus(
            network::mojom::CorsError::kCorsDisabledScheme)));
    return;
  }

  // Maybe update |credentials_mode| for fetch requests.
  if (request_.credentials_mode ==
      network::mojom::CredentialsMode::kSameOrigin) {
    // Match logic in devtools_url_loader_interceptor.cc
    // InterceptionJob::FollowRedirect.
    bool tainted_origin = false;
    if (redirect_in_progress_ && request_.request_initiator &&
        !url::IsSameOriginWith(request_.url, original_url_) &&
        !request_.request_initiator->IsSameOriginWith(original_url_)) {
      tainted_origin = true;
    }

    // Match logic in CorsURLLoader::StartNetworkRequest.
    const auto response_tainting = CalculateResponseTainting(
        should_check_cors, request_.mode, tainted_origin);
    original_crendentials_mode_ = request_.credentials_mode;
    request_.credentials_mode =
        network::cors::CalculateCredentialsFlag(request_.credentials_mode,
                                                response_tainting)
            ? network::mojom::CredentialsMode::kInclude
            : network::mojom::CredentialsMode::kOmit;
  }

  const bool should_add_origin_header =
      // Cross-origin requests that are not kNavigate nor kNoCors.
      should_check_cors ||
      // Same-origin requests except for GET and HEAD.
      (!is_cross_origin &&
       request_.method != net::HttpRequestHeaders::kGetMethod &&
       request_.method != net::HttpRequestHeaders::kHeadMethod);

  if (should_add_origin_header) {
    // Match logic in navigation_request.cc AddAdditionalRequestHeaders.
    url::Origin origin_header_value =
        request_.request_initiator.value_or(url::Origin());
    origin_header_value = content::Referrer::SanitizeOriginForRequest(
        request_.url, origin_header_value,
        blink::ReferrerUtils::NetToMojoReferrerPolicy(
            request_.referrer_policy));

    request_.headers.SetHeaderIfMissing(net::HttpRequestHeaders::kOrigin,
                                        origin_header_value.Serialize());
  }

  factory_->request_handler_->OnBeforeRequest(
      id_, &request_,
      base::BindOnce(&InterceptedRequest::BeforeRequestReceived,
                     weak_factory_.GetWeakPtr()),
      base::BindOnce(&InterceptedRequest::SendErrorAndCompleteImmediately,
                     weak_factory_.GetWeakPtr()));
}

void InterceptedRequest::OnLoaderCreated(
    mojo::PendingReceiver<network::mojom::TrustedHeaderClient> receiver) {
  DCHECK(current_request_uses_header_client_);

  header_client_receiver_.Bind(std::move(receiver));
}

// TrustedHeaderClient methods.

void InterceptedRequest::OnBeforeSendHeaders(
    const net::HttpRequestHeaders& headers,
    OnBeforeSendHeadersCallback callback) {
  if (!current_request_uses_header_client_) {
    std::move(callback).Run(net::OK, std::nullopt);
    return;
  }

  request_.headers = headers;
  std::move(callback).Run(net::OK, std::nullopt);
}

void InterceptedRequest::OnHeadersReceived(
    const std::string& headers,
    const net::IPEndPoint& remote_endpoint,
    const std::optional<net::SSLInfo>& ssl_info,
    OnHeadersReceivedCallback callback) {
  if (!current_request_uses_header_client_) {
    std::move(callback).Run(net::OK, std::nullopt, GURL());
    return;
  }

  current_headers_ = base::MakeRefCounted<net::HttpResponseHeaders>(headers);

  // The network service lets a redirect that the header client asks for go to
  // any URL, so name the one that it is about to follow.
  GURL redirect_url;
  std::string location;
  if (current_headers_->IsRedirect(&location)) {
    const net::RedirectInfo redirect_info =
        MakeRedirectInfo(request_, current_headers_.get(),
                         request_.url.Resolve(location), 0);
    redirect_url = redirect_info.new_url;
    OnResponseHeaders(current_headers_.get(), &redirect_info);
  } else {
    OnResponseHeaders(current_headers_.get(), nullptr);
  }
  std::move(callback).Run(net::OK, std::nullopt, redirect_url);
}

// URLLoaderClient methods.

void InterceptedRequest::OnReceiveEarlyHints(
    network::mojom::EarlyHintsPtr early_hints) {
  target_client_->OnReceiveEarlyHints(std::move(early_hints));
}

void InterceptedRequest::OnReceiveResponse(
    network::mojom::URLResponseHeadPtr head,
    mojo::ScopedDataPipeConsumerHandle body,
    std::optional<mojo_base::BigBuffer> cached_metadata) {
  // |current_headers_| may be null for cached responses where OnHeadersReceived
  // is not called.
  if (current_request_uses_header_client_ && current_headers_) {
    // Use the headers we got from OnHeadersReceived as that'll contain
    // Set-Cookie if it existed.
    head->headers = std::move(current_headers_);
  } else {
    OnResponseHeaders(head->headers.get(), nullptr);
  }
  KeepTimingAllowFailure(*head);

  target_client_->OnReceiveResponse(
      std::move(head),
      factory_->request_handler_->OnFilterResponseBody(id_, std::move(body)),
      std::move(cached_metadata));
}

void InterceptedRequest::OnReceiveRedirect(
    const net::RedirectInfo& redirect_info,
    network::mojom::URLResponseHeadPtr head) {
  // Whether to notify the client. True by default so that we always notify for
  // internal redirects that originate from the network process (for HSTS, etc).
  // False while a redirect is in-progress to avoid duplicate notifications.
  const bool notify_client = !redirect_in_progress_;

  // |current_headers_| may be null for synthetic redirects where
  // OnHeadersReceived is not called.
  if (current_request_uses_header_client_ && current_headers_) {
    // Use the headers we got from OnHeadersReceived as that'll contain
    // Set-Cookie if it existed.
    head->headers = std::move(current_headers_);
  }

  if (--redirect_limit_ == 0) {
    SendErrorAndCompleteImmediately(net::ERR_TOO_MANY_REDIRECTS);
    return;
  }

  if (notify_client) {
    OnResponseHeaders(head->headers.get(), &redirect_info);
  }
  redirect_in_progress_ = false;

  const auto original_url = request_.url;
  const auto original_method = request_.method;

  KeepTimingAllowFailure(*head);
  target_client_->OnReceiveRedirect(redirect_info, std::move(head));

  request_.url = redirect_info.new_url;
  request_.method = redirect_info.new_method;
  request_.site_for_cookies = redirect_info.new_site_for_cookies;
  request_.referrer = GURL(redirect_info.new_referrer);
  request_.referrer_policy = redirect_info.new_referrer_policy;

  // Each hop is a new request to the network service, which derives
  // Sec-Fetch-Site and the SameSite context of a navigation from the chain.
  if (!request_.navigation_redirect_chain.empty()) {
    request_.navigation_redirect_chain.push_back(redirect_info.new_url);
  }

  if (request_.trusted_params) {
    request_.trusted_params->isolation_info =
        request_.trusted_params->isolation_info.CreateForRedirect(
            url::Origin::Create(request_.url));
  }

  // Remove existing Cookie headers. They may be re-added after Restart().
  const std::vector<std::string> remove_headers{
      net::HttpRequestHeaders::kCookie};

  // Use common logic for sanitizing request headers including Origin and
  // Content-*.
  bool should_clear_upload;
  net::RedirectUtil::UpdateHttpRequest(original_url, original_method,
                                       redirect_info,
                                       std::make_optional(remove_headers),
                                       /*modified_headers=*/std::nullopt,
                                       &request_.headers, &should_clear_upload);

  if (should_clear_upload) {
    request_.request_body = nullptr;
  }
}

void InterceptedRequest::OnUploadProgress(int64_t current_position,
                                          int64_t total_size,
                                          OnUploadProgressCallback callback) {
  // Implement our own rate limiting for OnUploadProgress calls.
  if (!waiting_for_upload_progress_ack_) {
    waiting_for_upload_progress_ack_ = true;
    target_client_->OnUploadProgress(
        current_position, total_size,
        base::BindOnce(&InterceptedRequest::OnUploadProgressACK,
                       weak_factory_.GetWeakPtr()));
  }

  // Always execute the callback immediately to avoid a race between
  // URLLoaderClient_OnUploadProgress_ProxyToResponder::Run() (which would
  // otherwise be blocked on the target client executing the callback) and
  // CallOnComplete(). If CallOnComplete() is executed first the interface pipe
  // will be closed and the callback destructor will generate an assertion like:
  // "URLLoaderClient::OnUploadProgressCallback was destroyed without first
  // either being run or its corresponding binding being closed. It is an error
  // to drop response callbacks which still correspond to an open interface
  // pipe."
  std::move(callback).Run();
}

void InterceptedRequest::OnTransferSizeUpdated(int32_t transfer_size_diff) {
  target_client_->OnTransferSizeUpdated(transfer_size_diff);
}

void InterceptedRequest::OnComplete(
    const network::URLLoaderCompletionStatus& status) {
  // A failed request has nothing left to wait for.
  CallOnComplete(status, status.error_code == net::OK);
}

// URLLoader methods.

void InterceptedRequest::FollowRedirect(
    const std::vector<std::string>& removed_headers,
    const net::HttpRequestHeaders& modified_headers,
    const net::HttpRequestHeaders& modified_cors_exempt_headers,
    const std::optional<GURL>& new_url) {
  for (const std::string& name : removed_headers) {
    request_.headers.RemoveHeader(name);
  }
  request_.headers.MergeFrom(modified_headers);

  // If |OnURLLoaderClientError| was called then we're just waiting for the
  // connection error handler of |proxied_loader_receiver_|. Don't restart the
  // job since that'll create another URLLoader.
  if (!target_client_) {
    return;
  }

  // Normally we would call FollowRedirect on the target loader and it would
  // begin loading the redirected request. However, the request handler has to
  // see that request too, so restart the job instead.
  Restart();
}

void InterceptedRequest::SetPriority(net::RequestPriority priority,
                                     int32_t intra_priority_value) {
  if (target_loader_) {
    target_loader_->SetPriority(priority, intra_priority_value);
  }
}

// Helper methods.

void InterceptedRequest::BeforeRequestReceived(
    bool has_handler,
    bool cancel_with_unknown_scheme) {
  if (cancel_with_unknown_scheme) {
    SendErrorAndCompleteImmediately(factory_->unknown_scheme_error_);
    return;
  }
  if (target_loader_) {
    return;
  }
  // Loading cookies may finish after the network service disconnects.
  // The proxy owns all of its requests on IO, so the original document's
  // factory remains available until the last one finishes or the service dies.
  if (!factory_->target_factory_) {
    SendErrorAndCompleteImmediately(net::ERR_FAILED);
    return;
  }

  // The network service waits for the header client twice per response, so use
  // it only when a client handler needs the raw headers. Each redirect starts a
  // new loader and decides again.
  current_request_uses_header_client_ =
      has_handler &&
      factory_->url_loader_header_client_receiver_.is_bound();
  uint32_t options = options_;
  if (current_request_uses_header_client_) {
    options |= network::mojom::kURLLoadOptionUseHeaderClient;
  }
  auto client = proxied_client_receiver_.BindNewPipeAndPassRemote();
  // If the service dies before OnComplete, settle the fetch. Normal completion
  // and redirects both reset this receiver and cancel its disconnect handler.
  proxied_client_receiver_.set_disconnect_handler(base::BindOnce(
      &InterceptedRequest::SendErrorAndCompleteImmediately,
      weak_factory_.GetWeakPtr(), net::ERR_FAILED));
  factory_->target_factory_->CreateLoaderAndStart(
      target_loader_.BindNewPipeAndPassReceiver(), id_, options, request_,
      std::move(client), traffic_annotation_);
  if (original_crendentials_mode_) {
    // Restart recomputes credentials for the next hop after a redirect.
    request_.credentials_mode = *original_crendentials_mode_;
    original_crendentials_mode_.reset();
  }
}

void InterceptedRequest::KeepTimingAllowFailure(
    network::mojom::URLResponseHead& head) {
  // A CorsURLLoader remembers this across redirects, but serves one hop here.
  timing_allow_failed_ |= !head.timing_allow_passed;
  head.timing_allow_passed = !timing_allow_failed_;
}

void InterceptedRequest::OnResponseHeaders(
    const net::HttpResponseHeaders* headers,
    const net::RedirectInfo* redirect_info) {
  original_url_ = request_.url;
  if (redirect_info && !redirect_info->new_url.is_empty()) {
    redirect_in_progress_ = true;
  }
  factory_->request_handler_->OnResponse(id_, headers, redirect_info);
}

void InterceptedRequest::OnDestroy() {
  // We don't want any callbacks after this point.
  weak_factory_.InvalidateWeakPtrs();

  factory_->request_handler_->OnRequestComplete(id_, status_);

  if (target_client_ && !completed_) {
    target_client_->OnComplete(status_);
    completed_ = true;
  }

  // Destroys |this|.
  factory_->RemoveRequest(this);
}

void InterceptedRequest::OnURLLoaderClientError() {
  CallOnComplete(network::URLLoaderCompletionStatus(net::ERR_ABORTED),
                 /*wait_for_disconnect=*/true);
}

void InterceptedRequest::OnURLLoaderDisconnect() {
  loader_disconnected_ = true;

  // If CallOnComplete was already called, then this object is ready to be
  // deleted.
  if (!target_client_) {
    OnDestroy();
  }
}

void InterceptedRequest::CallOnComplete(
    const network::URLLoaderCompletionStatus& status,
    bool wait_for_disconnect) {
  status_ = status;

  if (target_client_) {
    target_client_->OnComplete(status);
    completed_ = true;
  }

  if (proxied_loader_receiver_.is_bound() &&
      wait_for_disconnect && !loader_disconnected_) {
    // Don't delete |this| yet. The response filter may still be reading the
    // body, and the client hears of the completion once the original loader is
    // gone. Also reset |target_client_| so we don't get its disconnect handler
    // called and then delete |this|.
    target_client_.reset();

    // Since the original client is gone no need to continue loading the
    // request.
    proxied_client_receiver_.reset();
    header_client_receiver_.reset();
    target_loader_.reset();

    // In case cookies are still loading, we don't want that causing
    // |target_client_| to be used later.
    weak_factory_.InvalidateWeakPtrs();
  } else {
    OnDestroy();
  }
}

void InterceptedRequest::SendErrorAndCompleteImmediately(int error_code) {
  SendErrorStatusAndCompleteImmediately(
      network::URLLoaderCompletionStatus(error_code));
}

void InterceptedRequest::SendErrorStatusAndCompleteImmediately(
    const network::URLLoaderCompletionStatus& status) {
  status_ = status;
  OnDestroy();
}

void InterceptedRequest::OnUploadProgressACK() {
  DCHECK(waiting_for_upload_progress_ack_);
  waiting_for_upload_progress_ack_ = false;
}

//==============================
// ProxyURLLoaderFactory
//==============================

ProxyURLLoaderFactory::ProxyURLLoaderFactory(
    mojo::PendingReceiver<network::mojom::URLLoaderFactory> factory_receiver,
    mojo::PendingRemote<network::mojom::URLLoaderFactory> target_factory_remote,
    mojo::PendingReceiver<network::mojom::TrustedURLLoaderHeaderClient>
        header_client_receiver,
    std::unique_ptr<InterceptedRequestHandler> request_handler)
    : request_handler_(std::move(request_handler)), weak_factory_(this) {
  CEF_REQUIRE_IOT();
  DCHECK(request_handler_);

  // Actual creation of the factory.
  if (target_factory_remote) {
    target_factory_.Bind(std::move(target_factory_remote));
    target_factory_.set_disconnect_handler(base::BindOnce(
        &ProxyURLLoaderFactory::OnTargetFactoryError, base::Unretained(this)));
  }
  proxy_receivers_.Add(this, std::move(factory_receiver));
  proxy_receivers_.set_disconnect_handler(base::BindRepeating(
      &ProxyURLLoaderFactory::MaybeDestroySelf, base::Unretained(this)));

  if (header_client_receiver) {
    url_loader_header_client_receiver_.Bind(std::move(header_client_receiver));
  }
}

ProxyURLLoaderFactory::~ProxyURLLoaderFactory() {
  CEF_REQUIRE_IOT();
}

// static
void ProxyURLLoaderFactory::CreateOnIOThread(
    mojo::PendingReceiver<network::mojom::URLLoaderFactory> factory_receiver,
    mojo::PendingRemote<network::mojom::URLLoaderFactory> target_factory,
    mojo::PendingReceiver<network::mojom::TrustedURLLoaderHeaderClient>
        header_client_receiver,
    ContextId context_id,
    std::unique_ptr<InterceptedRequestHandler> request_handler) {
  CEF_REQUIRE_IOT();
  auto proxy = base::WrapUnique(new ProxyURLLoaderFactory(
      std::move(factory_receiver), std::move(target_factory),
      std::move(header_client_receiver), std::move(request_handler)));

  // Set disconnect callback to remove proxy from map when disconnected.
  proxy->SetDisconnectCallback(base::BindOnce(
      [](ContextId context_id, ProxyURLLoaderFactory* proxy) {
        RemoveProxyFromMap(context_id, proxy);
      },
      context_id));

  // Add proxy to global map.
  AddProxyToMap(context_id, std::move(proxy));
}

void ProxyURLLoaderFactory::SetDisconnectCallback(
    DisconnectCallback on_disconnect) {
  CEF_REQUIRE_IOT();
  DCHECK(!destroyed_);
  on_disconnect_ = std::move(on_disconnect);
}

// static
void ProxyURLLoaderFactory::CreateProxy(
    content::BrowserContext* browser_context,
    network::URLLoaderFactoryBuilder& factory_builder,
    mojo::PendingRemote<network::mojom::TrustedURLLoaderHeaderClient>*
        header_client,
    std::unique_ptr<InterceptedRequestHandler> request_handler) {
  CEF_REQUIRE_UIT();
  DCHECK(request_handler);

  auto [factory_receiver, target_factory_remote] = factory_builder.Append();

  mojo::PendingReceiver<network::mojom::TrustedURLLoaderHeaderClient>
      header_client_receiver;
  if (header_client) {
    header_client_receiver = header_client->InitWithNewPipeAndPassReceiver();
  }

  // Get the ContextId on the UI thread while BrowserContext is known valid.
  ContextId context_id =
      ContextIdManager::GetInstance().GetContextId(browser_context);

  CEF_POST_TASK(CEF_IOT,
                base::BindOnce(&ProxyURLLoaderFactory::CreateOnIOThread,
                               std::move(factory_receiver),
                               std::move(target_factory_remote),
                               std::move(header_client_receiver), context_id,
                               std::move(request_handler)));
}

// static
void ProxyURLLoaderFactory::ClearProxiesForBrowserContextAsync(
    content::BrowserContext* browser_context) {
  CEF_REQUIRE_UIT();

  // Invalidate the context ID first. This prevents any pending CreateProxy
  // calls from adding new proxies for this context, since they will now
  // get kInvalidContextId when they try to look up the ID.
  ContextId context_id =
      ContextIdManager::GetInstance().InvalidateContextId(browser_context);

  if (context_id != kInvalidContextId) {
    CEF_POST_TASK(CEF_IOT,
                  base::BindOnce(&ClearProxiesForContextId, context_id));
  }
}

// static
void ProxyURLLoaderFactory::CreateProxyForWebContents(
    content::WebContents::Getter web_contents_getter,
    mojo::PendingReceiver<network::mojom::URLLoaderFactory> loader_receiver,
    std::unique_ptr<InterceptedRequestHandler> request_handler,
    net::Error unknown_scheme_error) {
  DCHECK(request_handler);

  // Always go to UI thread first to get the context_id while BrowserContext
  // is known to be valid.
  if (!CEF_CURRENTLY_ON_UIT()) {
    CEF_POST_TASK(
        CEF_UIT,
        base::BindOnce(&ProxyURLLoaderFactory::CreateProxyForWebContents,
                       web_contents_getter, std::move(loader_receiver),
                       std::move(request_handler), unknown_scheme_error));
    return;
  }

  CEF_REQUIRE_UIT();
  content::WebContents* web_contents = web_contents_getter.Run();
  if (!web_contents) {
    // WebContents is gone, don't create proxy.
    return;
  }

  content::BrowserContext* browser_context = web_contents->GetBrowserContext();
  ContextId context_id =
      ContextIdManager::GetInstance().GetContextId(browser_context);

  // Create the proxy on the IO thread with the context_id already known.
  CEF_POST_TASK(
      CEF_IOT,
      base::BindOnce(
          [](mojo::PendingReceiver<network::mojom::URLLoaderFactory>
                 loader_receiver,
             std::unique_ptr<InterceptedRequestHandler> request_handler,
             net::Error unknown_scheme_error, ContextId context_id) {
            CEF_REQUIRE_IOT();
            auto proxy = base::WrapUnique(new ProxyURLLoaderFactory(
                std::move(loader_receiver),
                mojo::PendingRemote<network::mojom::URLLoaderFactory>(),
                mojo::PendingReceiver<
                    network::mojom::TrustedURLLoaderHeaderClient>(),
                std::move(request_handler)));
            proxy->unknown_scheme_error_ = unknown_scheme_error;

            proxy->SetDisconnectCallback(base::BindOnce(
                [](ContextId context_id, ProxyURLLoaderFactory* proxy) {
                  RemoveProxyFromMap(context_id, proxy);
                },
                context_id));

            AddProxyToMap(context_id, std::move(proxy));
          },
          std::move(loader_receiver), std::move(request_handler),
          unknown_scheme_error, context_id));
}

void ProxyURLLoaderFactory::CreateLoaderAndStart(
    mojo::PendingReceiver<network::mojom::URLLoader> receiver,
    int32_t request_id,
    uint32_t options,
    const network::ResourceRequest& request,
    mojo::PendingRemote<network::mojom::URLLoaderClient> client,
    const net::MutableNetworkTrafficAnnotationTag& traffic_annotation) {
  CEF_REQUIRE_IOT();
  if (!CONTEXT_STATE_VALID()) {
    // Don't start a request while we're shutting down.
    return;
  }

  if (DisableRequestHandlingForTesting() && request.url.SchemeIsHTTPOrHTTPS()) {
    // This is the so-called pass-through, no-op option.
    if (target_factory_) {
      target_factory_->CreateLoaderAndStart(std::move(receiver), request_id,
                                            options, request, std::move(client),
                                            traffic_annotation);
    }
    return;
  }

  InterceptedRequest* req = new InterceptedRequest(
      this, request_id, options, request, traffic_annotation,
      std::move(receiver), std::move(client));
  requests_.insert(std::make_pair(request_id, base::WrapUnique(req)));
  req->Restart();
}

void ProxyURLLoaderFactory::Clone(
    mojo::PendingReceiver<network::mojom::URLLoaderFactory> factory) {
  CEF_REQUIRE_IOT();
  proxy_receivers_.Add(this, std::move(factory));
}

void ProxyURLLoaderFactory::OnLoaderCreated(
    int32_t request_id,
    mojo::PendingReceiver<network::mojom::TrustedHeaderClient> receiver) {
  CEF_REQUIRE_IOT();
  auto request_it = requests_.find(request_id);
  if (request_it != requests_.end()) {
    request_it->second->OnLoaderCreated(std::move(receiver));
  }
}

void ProxyURLLoaderFactory::OnLoaderForCorsPreflightCreated(
    const network::ResourceRequest& request,
    mojo::PendingReceiver<network::mojom::TrustedHeaderClient> receiver) {
  CEF_REQUIRE_IOT();
  new CorsPreflightRequest(std::move(receiver));
}

void ProxyURLLoaderFactory::OnTargetFactoryError() {
  // Stop calls to CreateLoaderAndStart() when |target_factory_| is invalid.
  target_factory_.reset();
  proxy_receivers_.Clear();

  MaybeDestroySelf();
}

void ProxyURLLoaderFactory::RemoveRequest(InterceptedRequest* request) {
  auto it = requests_.find(request->id());
  DCHECK(it != requests_.end());
  requests_.erase(it);

  MaybeDestroySelf();
}

void ProxyURLLoaderFactory::MaybeDestroySelf() {
  // In-flight requests (including redirects and keepalive) may still need
  // the downstream factory after the last upstream connection closes.
  if (!proxy_receivers_.empty() || !requests_.empty()) {
    return;
  }

  destroyed_ = true;

  // In some cases we may be destroyed before SetDisconnectCallback is called.
  if (on_disconnect_) {
    // Deletes |this|.
    std::move(on_disconnect_).Run(this);
  }
}

}  // namespace net_service
