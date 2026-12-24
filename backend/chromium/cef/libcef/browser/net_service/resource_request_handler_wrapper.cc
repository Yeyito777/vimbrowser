// Copyright (c) 2019 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#include "cef/libcef/browser/net_service/resource_request_handler_wrapper.h"

#include <memory>

#include "base/memory/raw_ptr.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/net_service/cookie_helper.h"
#include "cef/libcef/browser/net_service/proxy_url_loader_factory.h"
#include "cef/libcef/browser/net_service/response_filter_wrapper.h"
#include "cef/libcef/browser/prefs/browser_prefs.h"
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/app_manager.h"
#include "cef/libcef/common/net/scheme_registration.h"
#include "cef/libcef/common/request_impl.h"
#include "cef/libcef/common/response_impl.h"
#include "chrome/browser/profiles/profile.h"
#include "components/language/core/browser/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/browser/renderer_host/frame_tree_node.h"
#include "content/browser/renderer_host/render_frame_host_impl.h"
#include "content/browser/storage_partition_impl.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/web_contents.h"
#include "services/network/public/cpp/originating_process_id.h"
#include "services/network/public/cpp/tracker_list.h"
#include "third_party/blink/public/mojom/loader/resource_load_info.mojom-shared.h"
#include "ui/base/page_transition_types.h"
#include "url/origin.h"

namespace net_service {

namespace {

class InterceptedRequestHandlerWrapper : public InterceptedRequestHandler {
 public:
  struct RequestState {
    RequestState() = default;

    void Reset(CefRefPtr<CefResourceRequestHandler> handler,
               CefRefPtr<CefRequestImpl> pending_request,
               network::ResourceRequest* request,
               CancelRequestCallback cancel_callback) {
      handler_ = handler;
      pending_request_ = pending_request;
      pending_response_ = nullptr;
      request_ = request;
      cancel_callback_ = std::move(cancel_callback);
    }

    CefRefPtr<CefResourceRequestHandler> handler_;
    CefRefPtr<CefRequestImpl> pending_request_;
    CefRefPtr<CefResponseImpl> pending_response_;
    raw_ptr<network::ResourceRequest> request_;
    bool accept_language_added_ = false;
    CancelRequestCallback cancel_callback_;
  };

  struct PendingRequest {
    PendingRequest(int32_t request_id,
                   network::ResourceRequest* request,
                   OnBeforeRequestResultCallback callback,
                   CancelRequestCallback cancel_callback)
        : id_(request_id),
          request_(request),
          callback_(std::move(callback)),
          cancel_callback_(std::move(cancel_callback)) {}

    ~PendingRequest() {
      if (cancel_callback_) {
        std::move(cancel_callback_).Run(net::ERR_ABORTED);
      }
    }

    void Run(InterceptedRequestHandlerWrapper* self) {
      self->OnBeforeRequest(id_, request_, std::move(callback_),
                            std::move(cancel_callback_));
      request_ = nullptr;
    }

    const int32_t id_;
    raw_ptr<network::ResourceRequest, DisableDanglingPtrDetection> request_;
    OnBeforeRequestResultCallback callback_;
    CancelRequestCallback cancel_callback_;
  };

  // Observer to receive notification of CEF context or associated browser
  // destruction. Keepalive requests outlive the browser, so the context is
  // observed once the browser is gone.
  class DestructionObserver : public CefBrowserHostBase::Observer,
                              public CefContext::Observer {
   public:
    explicit DestructionObserver(CefBrowserHostBase* browser) {
      if (browser) {
        browser_info_ = browser->browser_info();
        browser->AddObserver(this);
      } else {
        CefContext::Get()->AddObserver(this);
      }
    }

    DestructionObserver(const DestructionObserver&) = delete;
    DestructionObserver& operator=(const DestructionObserver&) = delete;

    ~DestructionObserver() override {
      CEF_REQUIRE_UIT();
      if (!registered_) {
        return;
      }

      // Verify that the browser or context still exists before attempting to
      // remove the observer.
      if (browser_info_) {
        auto browser = browser_info_->browser();
        if (browser) {
          browser->RemoveObserver(this);
        }
      } else if (CefContext::Get()) {
        // Network requests may be torn down during shutdown, so we can't check
        // CONTEXT_STATE_VALID() here.
        CefContext::Get()->RemoveObserver(this);
      }
    }

    void SetWrapper(base::WeakPtr<InterceptedRequestHandlerWrapper> wrapper) {
      CEF_REQUIRE_IOT();
      wrapper_ = wrapper;
    }

    void OnBrowserDestroyed(CefBrowserHostBase* browser) override {
      CEF_REQUIRE_UIT();
      browser->RemoveObserver(this);
      browser_info_ = nullptr;
      if (!CONTEXT_STATE_VALID()) {
        registered_ = false;
        Notify(&InterceptedRequestHandlerWrapper::OnDestroyed);
        return;
      }
      CefContext::Get()->AddObserver(this);
      Notify(&InterceptedRequestHandlerWrapper::OnBrowserDestroyed);
    }

    void OnContextDestroyed() override {
      CEF_REQUIRE_UIT();
      CefContext::Get()->RemoveObserver(this);
      registered_ = false;
      Notify(&InterceptedRequestHandlerWrapper::OnDestroyed);
    }

   private:
    void Notify(void (InterceptedRequestHandlerWrapper::*method)()) {
      if (wrapper_.MaybeValid()) {
        // This will be a no-op if the WeakPtr is invalid.
        CEF_POST_TASK(CEF_IOT, base::BindOnce(method, wrapper_));
      }
    }

    scoped_refptr<CefBrowserInfo> browser_info_;
    bool registered_ = true;

    base::WeakPtr<InterceptedRequestHandlerWrapper> wrapper_;
  };

  // Holds state information for InterceptedRequestHandlerWrapper. State is
  // initialized on the UI thread and later passed to the *Wrapper object on
  // the IO thread.
  class InitState {
   public:
    InitState() = default;
    InitState(const InitState&) = delete;
    InitState& operator=(const InitState&) = delete;

    ~InitState() {
      if (destruction_observer_) {
        if (initialized_) {
          // Clear the reference added in
          // InterceptedRequestHandlerWrapper::SetInitialized().
          destruction_observer_->SetWrapper(nullptr);
        }
        DeleteDestructionObserver();
      }
    }

    void Initialize(content::BrowserContext* browser_context,
                    CefRefPtr<CefBrowserHostBase> browser,
                    CefRefPtr<CefFrame> frame,
                    bool is_navigation,
                    bool is_download,
                    const url::Origin& request_initiator) {
      CEF_REQUIRE_UIT();

      auto profile = Profile::FromBrowserContext(browser_context);
      auto cef_browser_context = CefBrowserContext::FromProfile(profile);
      browser_context_getter_ = cef_browser_context->getter();
      cookieable_schemes_ = cef_browser_context->GetCookieableSchemes();

      // We register to be notified of CEF context or browser destruction so
      // that we can stop accepting new requests and cancel pending/in-progress
      // requests in a timely manner (e.g. before we start asserting about
      // leaked objects during CEF shutdown).
      destruction_observer_ =
          std::make_unique<DestructionObserver>(browser.get());

      if (browser) {
        // These references will be released when the browser is destroyed.
        browser_ = browser;
        frame_ = frame;
      }

      is_navigation_ = is_navigation;
      is_download_ = is_download;
      request_initiator_ = request_initiator.Serialize();

      // Default values for standard headers.
      accept_language_ = browser_prefs::GetAcceptLanguageList(profile);
      DCHECK(!accept_language_.empty());
      user_agent_ =
          CefAppManager::Get()->GetContentClient()->browser()->GetUserAgent();
      DCHECK(!user_agent_.empty());
    }

    void DeleteDestructionObserver() {
      DCHECK(destruction_observer_);
      CEF_POST_TASK(
          CEF_UIT,
          base::BindOnce(&InitState::DeleteDestructionObserverOnUIThread,
                         std::move(destruction_observer_)));
    }

    const CefRefPtr<CefFrame>& GetFrame() {
      MaybeChangeMainFrame();
      return frame_;
    }

    void ResetFrame() { frame_.reset(); }

    static void DeleteDestructionObserverOnUIThread(
        std::unique_ptr<DestructionObserver> observer) {}

    // Only accessed on the UI thread.
    CefBrowserContext::Getter browser_context_getter_;

    bool initialized_ = false;

    CefRefPtr<CefBrowserHostBase> browser_;
    CefBrowserContext::CookieableSchemes cookieable_schemes_;

    bool is_navigation_ = true;
    bool is_download_ = false;
    CefString request_initiator_;

    // Default values for standard headers.
    std::string accept_language_;
    std::string user_agent_;

    // Used to route authentication and certificate callbacks through the
    // associated StoragePartition instance.
    mojo::PendingRemote<network::mojom::URLLoaderNetworkServiceObserver>
        url_loader_network_observer_;
    bool did_try_create_url_loader_network_observer_ = false;

    // Used to receive destruction notification.
    std::unique_ptr<DestructionObserver> destruction_observer_;

   private:
    void MaybeChangeMainFrame() {
      // WebContents may have additional main frames for prerendered pages,
      // bfcached pages, etc. Requests may start in a prerendered "about:blank"
      // frame, and we may need to switch such requests to active main frames
      // with proper origin urls.
      if (!browser_ || !frame_ || !frame_->IsMain()) {
        return;
      }
      // May return nullptr during browser initialization/destruction.
      if (auto main_frame = browser_->GetMainFrame()) {
        frame_ = main_frame;
      }
    }

    CefRefPtr<CefFrame> frame_;
  };

  // Manages InterceptedRequestHandlerWrapper initialization. The *Wrapper
  // object is owned by ProxyURLLoaderFactory and may be deleted before
  // SetInitialized() is called.
  struct InitHelper : base::RefCountedThreadSafe<InitHelper> {
   public:
    explicit InitHelper(InterceptedRequestHandlerWrapper* wrapper)
        : wrapper_(wrapper) {}

    InitHelper(const InitHelper&) = delete;
    InitHelper& operator=(const InitHelper&) = delete;

    void MaybeSetInitialized(std::unique_ptr<InitState> init_state) {
      CEF_POST_TASK(CEF_IOT, base::BindOnce(&InitHelper::SetInitialized, this,
                                            std::move(init_state)));
    }

    void Disconnect() {
      base::AutoLock lock_scope(lock_);
      wrapper_ = nullptr;
    }

   private:
    void SetInitialized(std::unique_ptr<InitState> init_state) {
      InterceptedRequestHandlerWrapper* wrapper;
      {
        base::AutoLock lock_scope(lock_);
        wrapper = wrapper_;
        wrapper_ = nullptr;
      }
      // May be nullptr if the InterceptedRequestHandlerWrapper has already
      // been deleted. This call may also delete it, and so call Disconnect().
      if (wrapper) {
        wrapper->SetInitialized(std::move(init_state));
      }
    }

    base::Lock lock_;
    raw_ptr<InterceptedRequestHandlerWrapper> wrapper_;
  };

  InterceptedRequestHandlerWrapper()
      : init_helper_(base::MakeRefCounted<InitHelper>(this)),
        weak_ptr_factory_(this) {}

  InterceptedRequestHandlerWrapper(const InterceptedRequestHandlerWrapper&) =
      delete;
  InterceptedRequestHandlerWrapper& operator=(
      const InterceptedRequestHandlerWrapper&) = delete;

  ~InterceptedRequestHandlerWrapper() override {
    CEF_REQUIRE_IOT();

    // There should be no in-progress requests during destruction, other than
    // keepalive requests whose BrowserContext went away after their browser.
    DCHECK(request_map_.empty() || browser_destroyed_);

    // Don't continue with initialization if we get deleted before
    // SetInitialized is called asynchronously.
    init_helper_->Disconnect();
  }

  scoped_refptr<InitHelper> init_helper() const { return init_helper_; }

  void SetInitialized(std::unique_ptr<InitState> init_state) {
    CEF_REQUIRE_IOT();
    DCHECK(!init_state_);
    init_state_ = std::move(init_state);

    // Check that the CEF context or associated browser was not destroyed
    // between the calls to Initialize and SetInitialized, in which case
    // we won't get a callback from DestructionObserver.
    const bool browser_destroyed =
        init_state_->browser_ &&
        !init_state_->browser_->browser_info()->browser();
    if ((browser_destroyed || !init_state_->browser_) &&
        !CONTEXT_STATE_VALID()) {
      OnDestroyed();
      return;
    }

    init_state_->initialized_ = true;
    init_state_->destruction_observer_->SetWrapper(
        weak_ptr_factory_.GetWeakPtr());
    if (browser_destroyed) {
      OnBrowserDestroyed();
    }

    // Continue any pending requests. A request that is canceled here may delete
    // |this| if it's the last one.
    PendingRequests pending_requests;
    pending_requests.swap(pending_requests_);
    for (const auto& request : pending_requests) {
      request->Run(this);
    }
  }

  static void TryCreateURLLoaderNetworkObserver(
      std::unique_ptr<PendingRequest> pending_request,
      CefRefPtr<CefFrame> frame,
      const CefBrowserContext::Getter& browser_context_getter,
      base::WeakPtr<InterceptedRequestHandlerWrapper> self) {
    CEF_REQUIRE_UIT();

    mojo::PendingRemote<network::mojom::URLLoaderNetworkServiceObserver>
        url_loader_network_observer;

    if (frame) {
      // The request will be associated with this frame/browser if it's valid,
      // otherwise the request will be canceled.
      content::RenderFrameHostImpl* rfh =
          static_cast<content::RenderFrameHostImpl*>(
              static_cast<CefFrameHostImpl*>(frame.get())
                  ->GetRenderFrameHost());
      if (rfh) {
        if (rfh->frame_tree_node() &&
            rfh->frame_tree_node()->navigation_request()) {
          // Associate the Observer with the current NavigationRequest. This is
          // necessary for |is_main_frame_request| to report true (the expected
          // value) in AllowCertificateError.
          // TODO(cef): This approach for retrieving the NavigationRequest is
          // deprecated, see https://crbug.com/1179502#c36.
          url_loader_network_observer =
              rfh->GetStoragePartition()
                  ->CreateURLLoaderNetworkObserverForNavigationRequest(
                      *(rfh->frame_tree_node()->navigation_request()));
        } else {
          // Associate the Observer with the RenderFrameHost.
          url_loader_network_observer = rfh->CreateURLLoaderNetworkObserver();
        }
      }
    } else {
      auto cef_browser_context = browser_context_getter.Run();
      auto browser_context = cef_browser_context
                                 ? cef_browser_context->AsBrowserContext()
                                 : nullptr;
      if (browser_context) {
        url_loader_network_observer =
            static_cast<content::StoragePartitionImpl*>(
                browser_context->GetDefaultStoragePartition())
                ->CreateURLLoaderNetworkObserverForServiceOrSharedWorker(
                    network::OriginatingProcessId::browser(), url::Origin());
      }
    }

    CEF_POST_TASK(CEF_IOT,
                  base::BindOnce(&InterceptedRequestHandlerWrapper::
                                     ContinueCreateURLLoaderNetworkObserver,
                                 self, std::move(pending_request),
                                 std::move(url_loader_network_observer)));
  }

  void ContinueCreateURLLoaderNetworkObserver(
      std::unique_ptr<PendingRequest> pending_request,
      mojo::PendingRemote<network::mojom::URLLoaderNetworkServiceObserver>
          url_loader_network_observer) {
    CEF_REQUIRE_IOT();

    DCHECK(!init_state_->did_try_create_url_loader_network_observer_);
    init_state_->did_try_create_url_loader_network_observer_ = true;
    init_state_->url_loader_network_observer_ =
        std::move(url_loader_network_observer);
    pending_request->Run(this);
  }

  // InterceptedRequestHandler methods:
  void OnBeforeRequest(int32_t request_id,
                       network::ResourceRequest* request,
                       OnBeforeRequestResultCallback callback,
                       CancelRequestCallback cancel_callback) override {
    CEF_REQUIRE_IOT();

    if (shutting_down_ || (browser_destroyed_ && !request->keepalive)) {
      // Abort immediately.
      std::move(cancel_callback).Run(net::ERR_ABORTED);
      return;
    }

    if (!init_state_) {
      // Queue requests until we're initialized.
      pending_requests_.push_back(std::make_unique<PendingRequest>(
          request_id, request, std::move(callback),
          std::move(cancel_callback)));
      return;
    }

    if (request->trusted_params &&
        !request->trusted_params->url_loader_network_observer &&
        !init_state_->did_try_create_url_loader_network_observer_) {
      // Redirected requests won't already have an observer, so we need to create
      // one.
      CEF_POST_TASK(
          CEF_UIT,
          base::BindOnce(&InterceptedRequestHandlerWrapper::
                             TryCreateURLLoaderNetworkObserver,
                         std::make_unique<PendingRequest>(
                             request_id, request, std::move(callback),
                             std::move(cancel_callback)),
                         init_state_->GetFrame(),
                         init_state_->browser_context_getter_,
                         weak_ptr_factory_.GetWeakPtr()));
      return;
    }

    // State already exists for redirected requests.
    RequestState* state = GetOrCreateState(request_id);

    if (init_state_->did_try_create_url_loader_network_observer_) {
      if (init_state_->url_loader_network_observer_) {
        request->trusted_params->url_loader_network_observer =
            std::move(init_state_->url_loader_network_observer_);
      }

      // Reset state so that the observer will be recreated on the next
      // redirect.
      init_state_->did_try_create_url_loader_network_observer_ = false;
    }

    // Add standard headers, if currently unspecified.
    if (!request->headers.HasHeader(net::HttpRequestHeaders::kAcceptLanguage)) {
      request->headers.SetHeaderIfMissing(
          net::HttpRequestHeaders::kAcceptLanguage,
          init_state_->accept_language_);
      state->accept_language_added_ = true;
    }
    request->headers.SetHeaderIfMissing(net::HttpRequestHeaders::kUserAgent,
                                        init_state_->user_agent_);

    // Requests for schemes that Chromium doesn't handle always fail.
    bool cancel_with_unknown_scheme =
        !scheme::IsInternalHandledScheme(request->url.scheme());
    const bool is_external = cancel_with_unknown_scheme;

    // Decide from the native request, before copying headers/body or creating
    // a CEF wrapper. Redirects re-enter here with the new URL. When capture
    // is active, the client still sees a blocked entry and its completion.
    const auto policy = init_state_->browser_
                            ? init_state_->browser_->request_policy()
                            : policy_without_browser_;
    const bool blocked = policy.block_trackers &&
                         network::IsTrackerRequest(request->url,
                                                   request->resource_type);
    CefRefPtr<CefRequestImpl> request_ptr;
    CefRefPtr<CefResourceRequestHandler> handler;
    if (policy.capture) {
      handler = GetHandler(request_id, request, &cancel_with_unknown_scheme,
                           request_ptr);
    }
    state->Reset(handler, handler ? request_ptr : nullptr, request,
                 std::move(cancel_callback));
    if (blocked) {
      std::move(state->cancel_callback_).Run(net::ERR_ABORTED);
      return;
    }

    auto exec_callback =
        base::BindOnce(std::move(callback), /*has_handler=*/!!handler,
                       is_external || cancel_with_unknown_scheme);
    if (!handler) {
      // Cookies will be handled by the NetworkService.
      std::move(exec_callback).Run();
      return;
    }

    if (state->accept_language_added_) {
      // The client has seen the "Accept-Language" header. Remove it so that it
      // can be re-added in URLRequestHttpJob::AddExtraHeaders with correct
      // ordering applied.
      request->headers.RemoveHeader(net::HttpRequestHeaders::kAcceptLanguage);
    }

    if (!cookie_helper::IsCookieableScheme(request->url,
                                           init_state_->cookieable_schemes_)) {
      // The scheme does not support cookies.
      std::move(exec_callback).Run();
      return;
    }

    // Load the cookies here so that the client sees them.
    cookie_helper::LoadCookies(
        init_state_->browser_context_getter_, *request,
        base::BindOnce(
            &InterceptedRequestHandlerWrapper::ContinueWithLoadedCookies,
            weak_ptr_factory_.GetWeakPtr(), request_id,
            std::move(exec_callback)));
  }

  void ContinueWithLoadedCookies(int32_t request_id,
                                 base::OnceClosure callback,
                                 const net::CookieAccessResultList& cookies) {
    CEF_REQUIRE_IOT();

    RequestState* state = GetState(request_id);
    if (!state) {
      // The request may have been canceled while the async callback was
      // pending.
      return;
    }

    if (!cookies.empty()) {
      const std::string& cookie_line =
          net::CanonicalCookie::BuildCookieLine(cookies);
      state->request_->headers.SetHeader(net::HttpRequestHeaders::kCookie,
                                         cookie_line);

      state->pending_request_->SetReadOnly(false);
      state->pending_request_->SetHeaderByName(net::HttpRequestHeaders::kCookie,
                                               cookie_line, true);
      state->pending_request_->SetReadOnly(true);
    }

    std::move(callback).Run();
  }

  void OnResponse(int32_t request_id,
                  const net::HttpResponseHeaders* headers,
                  const net::RedirectInfo* redirect_info) override {
    CEF_REQUIRE_IOT();

    RequestState* state = GetState(request_id);
    if (!state || !state->handler_) {
      // The request may have been canceled during destruction.
      return;
    }

    if (!state->pending_response_) {
      state->pending_response_ = new CefResponseImpl();
    } else {
      state->pending_response_->SetReadOnly(false);
    }
    if (headers) {
      state->pending_response_->SetResponseHeaders(*headers);
    }
    state->pending_response_->SetReadOnly(true);

    if (redirect_info) {
      // Update the |pending_request_| object with the new info.
      state->pending_request_->SetReadOnly(false);
      state->pending_request_->Set(*redirect_info);
      state->pending_request_->SetReadOnly(true);
    } else {
      state->handler_->OnResourceResponse(
          init_state_->browser_, init_state_->GetFrame(),
          state->pending_request_.get(), state->pending_response_.get());
    }
  }

  mojo::ScopedDataPipeConsumerHandle OnFilterResponseBody(
      int32_t request_id,
      mojo::ScopedDataPipeConsumerHandle body) override {
    CEF_REQUIRE_IOT();

    RequestState* state = GetState(request_id);
    if (!state) {
      // The request may have been canceled during destruction.
      return body;
    }

    if (state->handler_) {
      auto filter = state->handler_->GetResourceResponseFilter(
          init_state_->browser_, init_state_->GetFrame(),
          state->pending_request_.get(), state->pending_response_.get());
      if (filter) {
        return CreateResponseFilterHandler(
            filter, std::move(body),
            base::BindOnce(&InterceptedRequestHandlerWrapper::OnFilterError,
                           weak_ptr_factory_.GetWeakPtr(), request_id));
      }
    }

    return body;
  }

  void OnFilterError(int32_t request_id) {
    CEF_REQUIRE_IOT();

    RequestState* state = GetState(request_id);
    if (!state) {
      // The request may have been canceled while the async callback was
      // pending.
      return;
    }

    if (state->cancel_callback_) {
      std::move(state->cancel_callback_).Run(net::ERR_CONTENT_DECODING_FAILED);
    }
  }

  void OnRequestComplete(
      int32_t request_id,
      const network::URLLoaderCompletionStatus& status) override {
    CEF_REQUIRE_IOT();

    RequestState* state = GetState(request_id);
    if (!state) {
      // The request may have been aborted during initialization or canceled
      // during destruction. This method will always be called before a request
      // is deleted, so if the request is currently pending also remove it from
      // the list.
      if (!pending_requests_.empty()) {
        for (auto it = pending_requests_.begin(); it != pending_requests_.end();
             ++it) {
          if ((*it)->id_ == request_id) {
            pending_requests_.erase(it);
            break;
          }
        }
      }
      return;
    }

    CallHandlerOnComplete(state, status);
    RemoveState(request_id);
  }

 private:
  using RequestMap = std::map<int32_t, std::unique_ptr<RequestState>>;

  void CallHandlerOnComplete(RequestState* state,
                             const network::URLLoaderCompletionStatus& status) {
    if (!state->handler_ || !state->pending_request_) {
      return;
    }

    if (!state->pending_response_) {
      // If the request failed there may not be a response object yet.
      state->pending_response_ = new CefResponseImpl();
    } else {
      state->pending_response_->SetReadOnly(false);
    }
    state->pending_response_->SetError(
        static_cast<cef_errorcode_t>(status.error_code));
    state->pending_response_->SetReadOnly(true);

    state->handler_->OnResourceLoadComplete(
        init_state_->browser_, init_state_->GetFrame(),
        state->pending_request_.get(), state->pending_response_.get(),
        status.error_code == 0 ? UR_SUCCESS : UR_FAILED,
        status.encoded_body_length);
  }

  // Returns the client's handler, if any, that should be used for this request.
  CefRefPtr<CefResourceRequestHandler> GetHandler(
      int32_t request_id,
      const network::ResourceRequest* request,
      bool* disable_default_handling,
      CefRefPtr<CefRequestImpl>& request_ptr) const {
    if (!init_state_->browser_) {
      return nullptr;
    }
    CefRefPtr<CefClient> client = init_state_->browser_->GetClient();
    CefRefPtr<CefRequestHandler> request_handler =
        client ? client->GetRequestHandler() : nullptr;
    if (!request_handler) {
      return nullptr;
    }

    request_ptr = new CefRequestImpl();
    request_ptr->Set(request, request_id);
    request_ptr->SetReadOnly(true);
    return request_handler->GetResourceRequestHandler(
        init_state_->browser_, init_state_->GetFrame(), request_ptr.get(),
        init_state_->is_navigation_, init_state_->is_download_,
        init_state_->request_initiator_, *disable_default_handling);
  }

  RequestState* GetOrCreateState(int32_t request_id) {
    RequestState* state = GetState(request_id);
    if (!state) {
      state = new RequestState();
      request_map_.insert(std::make_pair(request_id, base::WrapUnique(state)));
    }
    return state;
  }

  RequestState* GetState(int32_t request_id) const {
    RequestMap::const_iterator it = request_map_.find(request_id);
    if (it != request_map_.end()) {
      return it->second.get();
    }
    return nullptr;
  }

  void RemoveState(int32_t request_id) {
    RequestMap::iterator it = request_map_.find(request_id);
    DCHECK(it != request_map_.end());
    if (it != request_map_.end()) {
      request_map_.erase(it);
    }
  }

  // Returns true if the request can finish without the client.
  static bool CanOutliveBrowser(const RequestState& state) {
    return state.cancel_callback_ && state.request_->keepalive;
  }

  // Detach from the associated browser when it's destroyed. As without this
  // proxy, keepalive requests carry on and may still start or redirect.
  // Trackers stay blocked. All other requests are canceled.
  void OnBrowserDestroyed() {
    CEF_REQUIRE_IOT();
    DCHECK(init_state_);

    // SetInitialized() may have been first to notice.
    if (!init_state_->browser_) {
      return;
    }

    policy_without_browser_ = init_state_->browser_->request_policy();
    policy_without_browser_.capture = false;
    browser_destroyed_ = true;

    RequestMap canceled;
    for (auto it = request_map_.begin(); it != request_map_.end();) {
      auto current = it++;
      if (!CanOutliveBrowser(*current->second)) {
        canceled.insert(request_map_.extract(current));
      }
    }

    // This is the last the client hears of any request.
    const network::URLLoaderCompletionStatus aborted(net::ERR_ABORTED);
    for (const auto& [key, value] : canceled) {
      CallHandlerOnComplete(value.get(), aborted);
    }
    for (const auto& [key, value] : request_map_) {
      CallHandlerOnComplete(value.get(), aborted);
      value->handler_ = nullptr;
    }

    // Clear objects that reference the browser.
    init_state_->browser_ = nullptr;
    init_state_->ResetFrame();

    CancelRequests(std::move(canceled));
  }

  // Stop accepting new requests and cancel pending/in-flight requests when the
  // CEF context is destroyed.
  void OnDestroyed() {
    CEF_REQUIRE_IOT();
    DCHECK(init_state_);

    init_state_->DeleteDestructionObserver();

    // Stop accepting new requests.
    shutting_down_ = true;

    // Stop the delivery of pending callbacks.
    weak_ptr_factory_.InvalidateWeakPtrs();

    // Take ownership of any pending requests.
    PendingRequests pending_requests;
    pending_requests.swap(pending_requests_);

    // Take ownership of any in-progress requests.
    RequestMap request_map;
    request_map.swap(request_map_);

    // Notify handlers for in-progress requests.
    for (const auto& [key, value] : request_map) {
      CallHandlerOnComplete(
          value.get(), network::URLLoaderCompletionStatus(net::ERR_ABORTED));
    }

    if (init_state_->browser_) {
      // Clear objects that reference the browser.
      init_state_->browser_ = nullptr;
      init_state_->ResetFrame();
    }

    // Execute cancel callbacks and delete pending and in-progress requests.
    // This may result in the request being torn down sooner, or it may be
    // ignored if the request is already in the process of being torn down. When
    // the last callback is executed it may result in |this| being deleted.
    pending_requests.clear();

    CancelRequests(std::move(request_map));
  }

  // May delete |this|.
  static void CancelRequests(RequestMap request_map) {
    for (auto& [key, value] : request_map) {
      auto state = std::move(value);
      if (state->cancel_callback_) {
        // The cancel callback may trigger a call to OnRequestComplete followed
        // by destruction of the InterceptedRequest that owns the
        // ResourceRequest. We therefore need to clear the
        // raw_ptr<ResourceRequest> first to avoid dangling pointer errors.
        state->request_ = nullptr;

        std::move(state->cancel_callback_).Run(net::ERR_ABORTED);
      }
    }
  }

  scoped_refptr<InitHelper> init_helper_;
  std::unique_ptr<InitState> init_state_;

  bool shutting_down_ = false;

  // Applies to requests without a browser. Takes over the browser's own policy,
  // minus capture, once that browser is destroyed.
  CefBrowserHostBase::RequestPolicy policy_without_browser_;
  bool browser_destroyed_ = false;

  RequestMap request_map_;

  using PendingRequests = std::vector<std::unique_ptr<PendingRequest>>;
  PendingRequests pending_requests_;

  base::WeakPtrFactory<InterceptedRequestHandlerWrapper> weak_ptr_factory_;
};

}  // namespace

std::unique_ptr<InterceptedRequestHandler> CreateInterceptedRequestHandler(
    content::BrowserContext* browser_context,
    content::RenderFrameHost* frame,
    bool is_navigation,
    bool is_download,
    const url::Origin& request_initiator) {
  CEF_REQUIRE_UIT();
  CHECK(browser_context);

  CefRefPtr<CefBrowserHostBase> browserPtr;
  CefRefPtr<CefFrame> framePtr;

  // |frame| may be nullptr for service worker requests.
  if (frame) {
    browserPtr = CefBrowserHostBase::GetBrowserForHost(frame);
    if (browserPtr) {
      // May return nullptr for excluded view requests.
      framePtr = browserPtr->GetFrameForHost(frame);
      if (!framePtr) {
        framePtr = browserPtr->GetMainFrame();
      }
    }
  }

  auto init_state =
      std::make_unique<InterceptedRequestHandlerWrapper::InitState>();
  init_state->Initialize(browser_context, browserPtr, framePtr, is_navigation,
                         is_download, request_initiator);

  auto wrapper = std::make_unique<InterceptedRequestHandlerWrapper>();
  wrapper->init_helper()->MaybeSetInitialized(std::move(init_state));

  return wrapper;
}

std::unique_ptr<InterceptedRequestHandler> CreateInterceptedRequestHandler(
    content::WebContents::Getter web_contents_getter,
    content::FrameTreeNodeId frame_tree_node_id,
    const network::ResourceRequest& request) {
  CEF_REQUIRE_UIT();

  content::WebContents* web_contents = web_contents_getter.Run();
  CHECK(web_contents);

  content::BrowserContext* browser_context = web_contents->GetBrowserContext();
  CHECK(browser_context);

  content::RenderFrameHost* frame = nullptr;

  if (request.is_outermost_main_frame ||
      static_cast<blink::mojom::ResourceType>(request.resource_type) ==
          blink::mojom::ResourceType::kMainFrame) {
    frame = web_contents->GetPrimaryMainFrame();
    CHECK(frame);
  } else {
    // May return nullptr for frames in inner WebContents.
    auto node = content::FrameTreeNode::GloballyFindByID(frame_tree_node_id);
    if (node) {
      frame = node->current_frame_host();

      // RFHs can move between FrameTreeNodes. Make sure this one hasn't. See
      // documentation on RenderFrameHost::GetFrameTreeNodeId() for background.
      if (content::WebContents::FromRenderFrameHost(frame) != web_contents) {
        frame = nullptr;
      }
    }

    if (!frame) {
      // Use the main frame for the CefBrowserHost.
      frame = web_contents->GetPrimaryMainFrame();
      CHECK(frame);
    }
  }

  CefRefPtr<CefBrowserHostBase> browserPtr;
  CefRefPtr<CefFrame> framePtr;

  browserPtr = CefBrowserHostBase::GetBrowserForHost(frame);
  if (browserPtr) {
    // May return nullptr for excluded view requests.
    framePtr = browserPtr->GetFrameForHost(frame);
    if (!framePtr) {
      framePtr = browserPtr->GetMainFrame();
    }
  }

  const bool is_navigation = ui::PageTransitionIsNewNavigation(
      static_cast<ui::PageTransition>(request.transition_type));
  // TODO(navigation): Can we determine the |is_download| value?
  const bool is_download = false;
  url::Origin request_initiator;
  if (request.request_initiator.has_value()) {
    request_initiator = *request.request_initiator;
  }

  auto init_state =
      std::make_unique<InterceptedRequestHandlerWrapper::InitState>();
  init_state->Initialize(browser_context, browserPtr, framePtr, is_navigation,
                         is_download, request_initiator);

  auto wrapper = std::make_unique<InterceptedRequestHandlerWrapper>();
  wrapper->init_helper()->MaybeSetInitialized(std::move(init_state));

  return wrapper;
}

}  // namespace net_service
