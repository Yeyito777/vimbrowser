// Copyright (c) 2013 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#include "cef/libcef/browser/request_context_impl.h"

#include "base/atomic_sequence_num.h"
#include "base/logging.h"
#include "cef/libcef/browser/browser_context.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/app_manager.h"
#include "cef/libcef/common/task_runner_impl.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/browser_task_traits.h"

namespace {

base::AtomicSequenceNumber g_next_id;

CefBrowserContext* GetCefBrowserContext(
    CefRefPtr<CefRequestContext> request_context) {
  CEF_REQUIRE_UIT();
  CefRefPtr<CefRequestContextImpl> request_context_impl =
      CefRequestContextImpl::GetOrCreateForRequestContext(request_context);
  CHECK(request_context_impl);
  auto* cef_browser_context = request_context_impl->GetBrowserContext();
  CHECK(cef_browser_context);
  return cef_browser_context;
}

}  // namespace

// CefBrowserContext

// static
CefRefPtr<CefRequestContext> CefRequestContext::GetGlobalContext() {
  // Verify that the context is in a valid state.
  if (!CONTEXT_STATE_VALID()) {
    DCHECK(false) << "context not valid";
    return nullptr;
  }

  CefRequestContextImpl::Config config;
  config.is_global = true;
  return CefRequestContextImpl::GetOrCreateRequestContext(std::move(config));
}

// static
CefRefPtr<CefRequestContext> CefRequestContext::CreateContext(
    const CefRequestContextSettings& settings,
    CefRefPtr<CefRequestContextHandler> handler) {
  // Verify that the context is in a valid state.
  if (!CONTEXT_STATE_VALID()) {
    DCHECK(false) << "context not valid";
    return nullptr;
  }

  // Verify that the settings structure is a valid size.
  if (!CEF_MEMBER_EXISTS(&settings, cookieable_schemes_exclude_defaults)) {
    DCHECK(false) << "invalid CefRequestContextSettings structure size";
    return nullptr;
  }

  CefRequestContextImpl::Config config;
  config.settings = settings;
  if (!CefContext::Get()->NormalizeRequestContextSettings(&config.settings)) {
    LOG(ERROR) << "Cannot open Vimbrowser request context";
    return nullptr;
  }
  config.handler = handler;
  config.unique_id = g_next_id.GetNext();
  return CefRequestContextImpl::GetOrCreateRequestContext(std::move(config));
}

// CefRequestContextImpl

CefRequestContextImpl::~CefRequestContextImpl() {
  CEF_REQUIRE_UIT();

  if (browser_context_) {
    browser_context_->RemoveCefRequestContext(this);
  }
}

// static
CefRefPtr<CefRequestContextImpl>
CefRequestContextImpl::CreateGlobalRequestContext(
    Profile& profile,
    const CefRequestContextSettings& settings) {
  CEF_REQUIRE_UIT();
  CHECK(!profile.IsOffTheRecord());
  Config config;
  config.is_global = true;
  config.settings = settings;
  CefString(&config.settings.cache_path) = profile.GetPath().value();
  CefRefPtr<CefRequestContextImpl> impl =
      new CefRequestContextImpl(std::move(config));
  impl->browser_context_ = new CefBrowserContext(impl.get());
  impl->browser_context_->Open(&profile);
  return impl;
}

// static
CefRefPtr<CefRequestContextImpl>
CefRequestContextImpl::GetOrCreateForRequestContext(
    CefRefPtr<CefRequestContext> request_context) {
  if (request_context.get()) {
    // Use the context from the provided CefRequestContext.
    return static_cast<CefRequestContextImpl*>(request_context.get());
  }

  // Use the global context.
  Config config;
  config.is_global = true;
  return CefRequestContextImpl::GetOrCreateRequestContext(std::move(config));
}

content::BrowserContext* CefRequestContextImpl::GetBrowserContext(
    CefRefPtr<CefRequestContext> request_context) {
  auto* browser_context =
      GetCefBrowserContext(request_context)->AsBrowserContext();
  CHECK(browser_context);
  return browser_context;
}

Profile* CefRequestContextImpl::GetProfile(
    CefRefPtr<CefRequestContext> request_context) {
  auto* profile = GetCefBrowserContext(request_context)->AsProfile();
  CHECK(profile);
  return profile;
}

bool CefRequestContextImpl::VerifyBrowserContext() const {
  if (!CEF_CURRENTLY_ON_UIT()) {
    DCHECK(false) << "called on invalid thread";
    return false;
  }

  if (!browser_context() || !browser_context()->IsInitialized()) {
    DCHECK(false) << "Uninitialized context";
    return false;
  }

  return true;
}

CefBrowserContext* CefRequestContextImpl::GetBrowserContext() {
  CHECK(VerifyBrowserContext());
  return browser_context();
}

void CefRequestContextImpl::ExecuteWhenBrowserContextInitialized(
    base::OnceClosure callback) {
  if (!CEF_CURRENTLY_ON_UIT()) {
    CEF_POST_TASK(
        CEF_UIT,
        base::BindOnce(
            &CefRequestContextImpl::ExecuteWhenBrowserContextInitialized, this,
            std::move(callback)));
    return;
  }

  browser_context()->StoreOrTriggerInitCallback(std::move(callback));
}

void CefRequestContextImpl::GetBrowserContext(
    scoped_refptr<base::SingleThreadTaskRunner> task_runner,
    BrowserContextCallback callback) {
  if (!task_runner.get()) {
    task_runner = CefTaskRunnerImpl::GetCurrentTaskRunner();
  }

  ExecuteWhenBrowserContextInitialized(base::BindOnce(
      [](CefRefPtr<CefRequestContextImpl> context,
         scoped_refptr<base::SingleThreadTaskRunner> task_runner,
         BrowserContextCallback callback) {
        CEF_REQUIRE_UIT();

        auto browser_context = context->browser_context();
        DCHECK(browser_context->IsInitialized());

        if (task_runner->BelongsToCurrentThread()) {
          // Execute the callback immediately.
          std::move(callback).Run(browser_context->getter());
        } else {
          // Execute the callback on the target thread.
          task_runner->PostTask(
              FROM_HERE,
              base::BindOnce(std::move(callback), browser_context->getter()));
        }
      },
      CefRefPtr<CefRequestContextImpl>(this), task_runner,
      std::move(callback)));
}

bool CefRequestContextImpl::IsSame(CefRefPtr<CefRequestContext> other) {
  CefRequestContextImpl* other_impl =
      static_cast<CefRequestContextImpl*>(other.get());
  if (!other_impl) {
    return false;
  }

  // Compare whether both are the global context.
  if (config_.is_global && other_impl->config_.is_global) {
    return true;
  }

  // Compare CefBrowserContext pointers if one has been associated.
  if (browser_context() && other_impl->browser_context()) {
    return (browser_context() == other_impl->browser_context());
  } else if (browser_context() || other_impl->browser_context()) {
    return false;
  }

  // Otherwise compare unique IDs.
  return (config_.unique_id == other_impl->config_.unique_id);
}

bool CefRequestContextImpl::IsGlobal() {
  return config_.is_global;
}

CefRefPtr<CefRequestContextHandler> CefRequestContextImpl::GetHandler() {
  return config_.handler;
}

CefRefPtr<CefCookieManager> CefRequestContextImpl::GetCookieManager(
    CefRefPtr<CefCompletionCallback> callback) {
  CefRefPtr<CefCookieManagerImpl> cookie_manager = new CefCookieManagerImpl();
  InitializeCookieManagerInternal(cookie_manager, callback);
  return cookie_manager.get();
}

// static
CefRefPtr<CefRequestContextImpl>
CefRequestContextImpl::GetOrCreateRequestContext(Config&& config) {
  if (config.is_global) {
    // Return the singleton global context.
    return static_cast<CefRequestContextImpl*>(
        CefAppManager::Get()->GetGlobalRequestContext().get());
  }

  CefRefPtr<CefRequestContextImpl> context =
      new CefRequestContextImpl(std::move(config));

  // Initialize ASAP so that any tasks blocked on initialization will execute.
  if (CEF_CURRENTLY_ON_UIT()) {
    context->Initialize();
  } else {
    CEF_POST_TASK(CEF_UIT,
                  base::BindOnce(&CefRequestContextImpl::Initialize, context));
  }

  return context;
}

CefRequestContextImpl::CefRequestContextImpl(
    CefRequestContextImpl::Config&& config)
    : config_(std::move(config)) {}

void CefRequestContextImpl::Initialize() {
  CEF_REQUIRE_UIT();

  DCHECK(!browser_context_);

  if (config_.settings.cache_path.length) {
    browser_context_ = CefBrowserContext::FromCachePath(
        base::FilePath(CefString(&config_.settings.cache_path)));
  }

  if (browser_context_) {
    browser_context_->AddCefRequestContext(this);
    config_.settings = browser_context_->settings();
  } else {
    browser_context_ = new CefBrowserContext(this);
    browser_context_->Open(nullptr);
  }

  if (config_.handler) {
    browser_context_->StoreOrTriggerInitCallback(base::BindOnce(
        &CefRequestContextImpl::BrowserContextInitialized, this));
  }
}

void CefRequestContextImpl::BrowserContextInitialized() {
  // Always post, even if initialization completed synchronously.
  CEF_POST_TASK(
      CEF_UIT,
      base::BindOnce(&CefRequestContextHandler::OnRequestContextInitialized,
                     config_.handler, CefRefPtr<CefRequestContext>(this)));
}

void CefRequestContextImpl::InitializeCookieManagerInternal(
    CefRefPtr<CefCookieManagerImpl> cookie_manager,
    CefRefPtr<CefCompletionCallback> callback) {
  GetBrowserContext(content::GetUIThreadTaskRunner({}),
                    base::BindOnce(
                        [](CefRefPtr<CefCookieManagerImpl> cookie_manager,
                           CefRefPtr<CefCompletionCallback> callback,
                           CefBrowserContext::Getter browser_context_getter) {
                          cookie_manager->Initialize(browser_context_getter,
                                                     callback);
                        },
                        cookie_manager, callback));
}

CefBrowserContext* CefRequestContextImpl::browser_context() const {
  return browser_context_;
}
