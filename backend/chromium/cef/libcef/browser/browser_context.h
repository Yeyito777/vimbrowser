// Copyright (c) 2011 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_BROWSER_CONTEXT_IMPL_H_
#define CEF_LIBCEF_BROWSER_BROWSER_CONTEXT_IMPL_H_
#pragma once

#include <optional>
#include <memory>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "base/synchronization/lock.h"
#include "base/task/sequenced_task_runner_helpers.h"
#include "cef/include/cef_request_context_handler.h"
#include "cef/libcef/browser/iothread_state.h"
#include "chrome/browser/profiles/profile_observer.h"
#include "chrome/common/plugin.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "ui/base/page_transition_types.h"
#include "url/origin.h"

/*
// Classes used in request processing (network, storage, service, etc.):
//
// WC = WebContents
//  Content API representation of a browser. Created by BHI or the system (for
//  popups) and owned by BHI. Keeps a pointer to the content::BrowserContext.
//
// BHI = CefBrowserHostBase
//  Implements the CefBrowser and CefBrowserHost interfaces which are exposed
//  to clients. References an RCI instance. Owns a WC. Lifespan is controlled
//  by client references and CefBrowserInfoManager (until the browser has
//  closed).
//
// RCI = CefRequestContextImpl
//  Implements the CefRequestContext interface which is exposed to clients.
//  Creates or references a BC. Lifespan is controlled by client references and
//  BrowserMainParts (for the global RCI).
//
// BC = CefBrowserContext
//   Is/owns the content::BrowserContext which is the entry point from WC.
//   Owns the IOTS and creates the SPI indirectly. Potentially shared by
//   multiple RCI. Deletes itself when no longer needed by RCI.
//
// SPI = content::StoragePartitionImpl
//   Owns storage-related objects like Quota, IndexedDB, Cache, etc. Created by
//   StoragePartitionImplMap::Get(). Life span is controlled indirectly by BC.
//
// IOTS = CefIOThreadState
//   Stores state for access on the IO thread. Life span is controlled by BC.
//
//
// Relationship diagram:
//   ref = reference (CefRefPtr/scoped_refptr)
//   own = ownership (std::unique_ptr)
//   ptr = raw pointer
//
// BHI -ref-> RCI -ptr-> BC -own-> SPI, IOTS
//                      ^
// BHI -own-> WC -ptr--/
//
//
// How shutdown works:
// 1. CefBrowserHostBase::DestroyBrowser is called on the UI thread after the
//    browser is closed and deletes the WebContents.
// 1. CefBrowserHostBase is destroyed on any thread when the last reference
//    is released.
// 2. CefRequestContextImpl is destroyed (possibly asynchronously) on the UI
//    thread when the last reference is released.
// 3. CefBrowserContext is destroyed on the UI thread when no longer needed
//    by any CefRequestContextImpl (via RemoveCefRequestContext).
// 4. CefIOThreadState is destroyed asynchronously on the IO thread after
//    the owning CefBrowserContext is destroyed.
*/

namespace content {
class BrowserContext;
}  // namespace content

class CefRequestContextImpl;
class Profile;
class ScopedProfileKeepAlive;

// Revocable access to the handler of a profile's only request context. Request
// factories hold this instead of the handler because they can outlive the
// context, e.g. for a worker on a profile that another context still uses.
class CefSoleContextHandler
    : public base::RefCountedThreadSafe<CefSoleContextHandler> {
 public:
  explicit CefSoleContextHandler(CefRefPtr<CefRequestContextHandler> handler);

  CefSoleContextHandler(const CefSoleContextHandler&) = delete;
  CefSoleContextHandler& operator=(const CefSoleContextHandler&) = delete;

  // Safe to call on any thread. Returns nullptr once revoked.
  CefRefPtr<CefRequestContextHandler> Get() const;
  void Revoke();

 private:
  friend class base::RefCountedThreadSafe<CefSoleContextHandler>;
  ~CefSoleContextHandler();

  mutable base::Lock lock_;
  CefRefPtr<CefRequestContextHandler> handler_;
};

// Main entry point for configuring behavior on a per-RequestContext basis. The
// content::BrowserContext represented by this class is passed to
// WebContents::Create in CefBrowserHostBase::CreateInternal. Only accessed on
// the UI thread unless otherwise indicated.
class CefBrowserContext final : public ProfileObserver {
 public:
  CefBrowserContext(const CefBrowserContext&) = delete;
  CefBrowserContext& operator=(const CefBrowserContext&) = delete;

  // Returns the existing instance, if any, associated with the specified
  // |cache_path|.
  static CefBrowserContext* FromCachePath(const base::FilePath& cache_path);

  // Returns the underlying CefBrowserContext, if any.
  static CefBrowserContext* FromBrowserContext(
      const content::BrowserContext* context);
  static CefBrowserContext* FromProfile(const Profile* profile);

  content::BrowserContext* AsBrowserContext();
  Profile* AsProfile();
  bool IsInitialized() const;
  void StoreOrTriggerInitCallback(base::OnceClosure callback);

  // For requests that no browser made (e.g. from workers). Null unless exactly
  // one request context uses this profile and it has a handler, because nothing
  // else identifies the context that such a request belongs to.
  scoped_refptr<CefSoleContextHandler> sole_context_handler() const {
    return sole_context_handler_;
  }

  // Called from CefRequestContextImpl methods of the same name.
  void RegisterSchemeHandlerFactory(const CefString& scheme_name,
                                    const CefString& domain_name,
                                    CefRefPtr<CefSchemeHandlerFactory> factory);
  void ClearSchemeHandlerFactories();

  network::mojom::NetworkContext* GetNetworkContext();

  using CookieableSchemes = std::optional<std::vector<std::string>>;

  // Returns the schemes associated with this context specifically, or the
  // global configuration if unset.
  CookieableSchemes GetCookieableSchemes() const;
  static CookieableSchemes GetGlobalCookieableSchemes();

  // These accessors are safe to call from any thread because the values don't
  // change during this object's lifespan.
  const CefRequestContextSettings& settings() const { return settings_; }
  base::FilePath cache_path() const { return cache_path_; }
  scoped_refptr<CefIOThreadState> iothread_state() const {
    return iothread_state_;
  }

  // Used to hold a WeakPtr reference to this this object. The Getter returns
  // nullptr if this object has already been destroyed.
  using Getter = base::RepeatingCallback<CefBrowserContext*()>;
  Getter getter() const { return getter_; }

 private:
  friend class CefRequestContextImpl;
  friend class base::DeleteHelper<CefBrowserContext>;

  // The constructing request owns the first reference. Only request contexts
  // own this object, on the UI thread. Unregister synchronously at last release
  // so another request can open the same path before DeleteSoon runs.
  explicit CefBrowserContext(CefRequestContextImpl* request_context);
  ~CefBrowserContext() override;
  void AddCefRequestContext(CefRequestContextImpl* request_context);
  void RemoveCefRequestContext(CefRequestContextImpl* request_context);
  void ResetSoleContextHandler();

  struct Pending;
  void Open(Profile* primary);
  void AttachProfile(Profile* profile);
  void ProfileReady(std::unique_ptr<Pending> pending, Profile* profile);
  void OnProfileWillBeDestroyed(Profile* profile) override;

  bool ready_ = false;
  std::vector<raw_ptr<CefRequestContextImpl>> request_contexts_;
  scoped_refptr<CefSoleContextHandler> sole_context_handler_;
  raw_ptr<Profile> profile_ = nullptr;
  std::unique_ptr<ScopedProfileKeepAlive> profile_keep_alive_;
  base::WeakPtr<Pending> pending_;

  const CefRequestContextSettings settings_;
  const base::FilePath cache_path_;
  scoped_refptr<CefIOThreadState> iothread_state_;
  CookieableSchemes cookieable_schemes_;

  Getter getter_;
  base::WeakPtrFactory<CefBrowserContext> weak_ptr_factory_;
};

#endif  // CEF_LIBCEF_BROWSER_BROWSER_CONTEXT_IMPL_H_
