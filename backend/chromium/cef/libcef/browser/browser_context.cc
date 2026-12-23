// Copyright (c) 2012 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/browser_context.h"

#include <memory>
#include <utility>

#include "base/containers/flat_map.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/threading/thread_restrictions.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/net_service/proxy_url_loader_factory.h"
#include "cef/libcef/browser/prefs/browser_prefs.h"
#include "cef/libcef/browser/request_context_impl.h"
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/cef_switches.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/prefs/session_startup_pref.h"
#include "chrome/browser/profiles/keep_alive/profile_keep_alive_types.h"
#include "chrome/browser/profiles/keep_alive/scoped_profile_keep_alive.h"
#include "chrome/browser/profiles/off_the_record_profile_impl.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"

namespace {

// Non-owning, UI-thread-only indices. A persistent profile may need network
// settings before it has a Profile pointer. In-memory contexts never appear
// in the path index, even when Profile::GetPath returns their parent's path.
struct ContextIndex {
  base::flat_map<base::FilePath, raw_ptr<CefBrowserContext>> by_path;
  base::flat_map<const content::BrowserContext*, raw_ptr<CefBrowserContext>>
      by_context;
};

ContextIndex& Contexts() {
  CEF_REQUIRE_UIT();
  static base::NoDestructor<ContextIndex> contexts;
  return *contexts;
}

CefBrowserContext* GetSelf(base::WeakPtr<CefBrowserContext> self) {
  CEF_REQUIRE_UIT();
  return self.get();
}

CefBrowserContext::CookieableSchemes MakeSupportedSchemes(
    const CefString& schemes_list,
    bool include_defaults) {
  if (schemes_list.empty() && include_defaults) {
    // No explicit registration of schemes.
    return std::nullopt;
  }

  std::vector<std::string> all_schemes;
  if (!schemes_list.empty()) {
    all_schemes =
        base::SplitString(schemes_list.ToString(), std::string(","),
                          base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  }

  if (include_defaults) {
    // Add default schemes that should always support cookies.
    // This list should match CookieMonster::kDefaultCookieableSchemes.
    all_schemes.push_back("http");
    all_schemes.push_back("https");
    all_schemes.push_back("ws");
    all_schemes.push_back("wss");
  }

  return std::make_optional(all_schemes);
}

template <typename T>
CefBrowserContext::CookieableSchemes MakeSupportedSchemes(const T& settings) {
  return MakeSupportedSchemes(CefString(&settings.cookieable_schemes_list),
                              !settings.cookieable_schemes_exclude_defaults);
}

}  // namespace

CefSoleContextHandler::CefSoleContextHandler(
    CefRefPtr<CefRequestContextHandler> handler)
    : handler_(std::move(handler)) {}

CefSoleContextHandler::~CefSoleContextHandler() = default;

CefRefPtr<CefRequestContextHandler> CefSoleContextHandler::Get() const {
  base::AutoLock lock_scope(lock_);
  return handler_;
}

void CefSoleContextHandler::Revoke() {
  // Release the client's object outside of the lock.
  CefRefPtr<CefRequestContextHandler> handler;
  base::AutoLock lock_scope(lock_);
  handler.swap(handler_);
}

// Deferred callbacks may retain a CefRequestContextImpl, which owns this
// context. Let ProfileManager own the queue through its completion callback.
// Cancellation or failure drops the queue and all outstanding references.
struct CefBrowserContext::Pending {
  std::vector<base::OnceClosure> callbacks;
  base::WeakPtrFactory<Pending> weak_factory{this};
};

CefBrowserContext::CefBrowserContext(CefRequestContextImpl* request_context)
    : request_contexts_{request_context},
      settings_(request_context->settings()),
      cache_path_(CefString(&settings_.cache_path)),
      iothread_state_(base::MakeRefCounted<CefIOThreadState>()),
      cookieable_schemes_(MakeSupportedSchemes(settings_)),
      weak_ptr_factory_(this) {
  CEF_REQUIRE_UIT();
  getter_ = base::BindRepeating(GetSelf, weak_ptr_factory_.GetWeakPtr());
  if (!cache_path_.empty()) {
    CHECK(Contexts().by_path.emplace(cache_path_, this).second);
  }
  ResetSoleContextHandler();
}

CefBrowserContext::~CefBrowserContext() {
  CEF_REQUIRE_UIT();
  DCHECK(request_contexts_.empty());
  DCHECK(!profile_);
}

void CefBrowserContext::AddCefRequestContext(
    CefRequestContextImpl* request_context) {
  CEF_REQUIRE_UIT();
  CHECK(!request_contexts_.empty());
  request_contexts_.push_back(request_context);
  ResetSoleContextHandler();
}

void CefBrowserContext::RemoveCefRequestContext(
    CefRequestContextImpl* request_context) {
  CEF_REQUIRE_UIT();
  CHECK_EQ(std::erase(request_contexts_, request_context), 1u);
  ResetSoleContextHandler();
  if (!request_contexts_.empty()) {
    return;
  }

  if (!cache_path_.empty()) {
    CHECK_EQ(Contexts().by_path.erase(cache_path_), 1u);
  }
  weak_ptr_factory_.InvalidateWeakPtrs();

  if (profile_) {
    Profile* profile = profile_;
    OnProfileWillBeDestroyed(profile);
    if (cache_path_.empty()) {
      profile->GetOriginalProfile()->DestroyOffTheRecordProfile(profile);
    }
  }
  profile_keep_alive_.reset();

  // A request can release its last reference inside an initialization callback.
  content::GetUIThreadTaskRunner({})->DeleteSoon(FROM_HERE, this);
}

void CefBrowserContext::Open(Profile* primary) {
  CEF_REQUIRE_UIT();
  auto pending = std::make_unique<Pending>();
  pending_ = pending->weak_factory.GetWeakPtr();
  if (primary) {
    ProfileReady(std::move(pending), primary);
    return;
  }

  if (!cache_path_.empty()) {
    // Network interception needs the Profile during final service startup.
    // Requests must wait until startup has actually completed.
    g_browser_process->profile_manager()->CreateProfileAsync(
        cache_path_,
        base::BindOnce(&CefBrowserContext::ProfileReady,
                       weak_ptr_factory_.GetWeakPtr(), std::move(pending)),
        base::BindOnce(&CefBrowserContext::AttachProfile,
                       weak_ptr_factory_.GetWeakPtr()));
    return;
  }

  // Only an explicitly in-memory context can create an OTR profile.
  auto* parent = ProfileManager::GetPrimaryProfileIfLoaded();
  if (!parent) {
    ProfileReady(std::move(pending), nullptr);
    return;
  }
  base::ScopedAllowBlockingForTesting allow_blocking;
  auto* profile = parent->GetOffTheRecordProfile(
      Profile::OTRProfileID::CreateUniqueForCEF(), /*create_if_needed=*/true);
  AttachProfile(profile);
  static_cast<OffTheRecordProfileImpl*>(profile)->Init();
  parent->NotifyOffTheRecordProfileCreated(profile);
  ProfileReady(std::move(pending), profile);
}

void CefBrowserContext::AttachProfile(Profile* profile) {
  CEF_REQUIRE_UIT();
  CHECK(profile);
  CHECK(!profile_);
  CHECK_EQ(cache_path_.empty(), profile->IsOffTheRecord());
  if (!cache_path_.empty()) {
    CHECK_EQ(profile->GetPath(), cache_path_);
    profile_keep_alive_ = std::make_unique<ScopedProfileKeepAlive>(
        profile, ProfileKeepAliveOrigin::kProfileCreationFlow);
  }
  profile_ = profile;
  profile_->AddObserver(this);
  CHECK(Contexts().by_context.emplace(profile, this).second);
}

void CefBrowserContext::ProfileReady(std::unique_ptr<Pending> pending,
                                     Profile* profile) {
  CEF_REQUIRE_UIT();
  if (!profile) {
    LOG(ERROR) << "Failed to initialize request context " << cache_path_;
    pending_.reset();
    return;
  }

  // Primary and already-loaded profiles skip the creation callback.
  if (!profile_) {
    AttachProfile(profile);
  }
  CHECK_EQ(profile_, profile);
  if (!profile->IsOffTheRecord()) {
    // ProfileImpl reads this setting on the next application startup.
    profile->GetPrefs()->SetInteger(
        prefs::kRestoreOnStartup,
        settings_.persist_session_cookies
            ? SessionStartupPref::kPrefValueLast
            : SessionStartupPref::kPrefValueNewTab);
  }
  browser_prefs::SetInitialProfilePrefs(profile);

  pending_.reset();
  ready_ = true;
  for (auto& callback : pending->callbacks) {
    std::move(callback).Run();
  }
}

void CefBrowserContext::OnProfileWillBeDestroyed(Profile* profile) {
  CHECK_EQ(profile_, profile);
  CHECK_EQ(Contexts().by_context.erase(profile), 1u);
  if (sole_context_handler_) {
    sole_context_handler_->Revoke();
    sole_context_handler_ = nullptr;
  }
  profile_->RemoveObserver(this);
  profile_ = nullptr;
  ready_ = false;
  pending_.reset();
  weak_ptr_factory_.InvalidateWeakPtrs();
  net_service::ProxyURLLoaderFactory::ClearProxiesForBrowserContextAsync(profile);
}

content::BrowserContext* CefBrowserContext::AsBrowserContext() {
  return profile_;
}

Profile* CefBrowserContext::AsProfile() {
  return profile_;
}

bool CefBrowserContext::IsInitialized() const {
  CEF_REQUIRE_UIT();
  return ready_;
}

void CefBrowserContext::StoreOrTriggerInitCallback(base::OnceClosure callback) {
  CEF_REQUIRE_UIT();
  if (ready_) {
    std::move(callback).Run();
  } else if (pending_) {
    pending_->callbacks.push_back(std::move(callback));
  }
}

// static
CefBrowserContext* CefBrowserContext::FromCachePath(
    const base::FilePath& cache_path) {
  const auto& paths = Contexts().by_path;
  const auto it = paths.find(cache_path);
  return it == paths.end() ? nullptr : it->second.get();
}

// static
CefBrowserContext* CefBrowserContext::FromBrowserContext(
    const content::BrowserContext* context) {
  const auto& contexts = Contexts().by_context;
  const auto it = contexts.find(context);
  return it == contexts.end() ? nullptr : it->second.get();
}

// static
CefBrowserContext* CefBrowserContext::FromProfile(const Profile* profile) {
  return FromBrowserContext(profile);
}

void CefBrowserContext::ResetSoleContextHandler() {
  CEF_REQUIRE_UIT();
  // Factories created for the previous set of contexts must not reach a handler
  // again, even if the same context later becomes the only one.
  if (auto previous = std::move(sole_context_handler_)) {
    previous->Revoke();
  }
  if (request_contexts_.size() == 1) {
    if (auto handler = request_contexts_.front()->GetHandler()) {
      sole_context_handler_ =
          base::MakeRefCounted<CefSoleContextHandler>(std::move(handler));
    }
  }
}

void CefBrowserContext::RegisterSchemeHandlerFactory(
    const CefString& scheme_name,
    const CefString& domain_name,
    CefRefPtr<CefSchemeHandlerFactory> factory) {
  CEF_POST_TASK(
      CEF_IOT,
      base::BindOnce(&CefIOThreadState::RegisterSchemeHandlerFactory,
                     iothread_state_, scheme_name, domain_name, factory));
}

void CefBrowserContext::ClearSchemeHandlerFactories() {
  CEF_POST_TASK(CEF_IOT,
                base::BindOnce(&CefIOThreadState::ClearSchemeHandlerFactories,
                               iothread_state_));
}

network::mojom::NetworkContext* CefBrowserContext::GetNetworkContext() {
  CEF_REQUIRE_UIT();
  auto browser_context = AsBrowserContext();
  return browser_context->GetDefaultStoragePartition()->GetNetworkContext();
}

CefBrowserContext::CookieableSchemes CefBrowserContext::GetCookieableSchemes()
    const {
  CEF_REQUIRE_UIT();
  return cookieable_schemes_;
}

// static
CefBrowserContext::CookieableSchemes
CefBrowserContext::GetGlobalCookieableSchemes() {
  CEF_REQUIRE_UIT();

  static base::NoDestructor<CookieableSchemes> schemes(
      []() { return MakeSupportedSchemes(CefContext::Get()->settings()); }());
  return *schemes;
}
