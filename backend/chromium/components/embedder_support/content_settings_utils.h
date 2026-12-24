// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_EMBEDDER_SUPPORT_CONTENT_SETTINGS_UTILS_H_
#define COMPONENTS_EMBEDDER_SUPPORT_CONTENT_SETTINGS_UTILS_H_

#include <optional>

#include "content/public/browser/allow_service_worker_result.h"
#include "url/origin.h"

class GURL;
class HostContentSettingsMap;

namespace blink {
class StorageKey;
}  // namespace blink

namespace content_settings {
class CookieSettings;
}  // namespace content_settings

namespace net {
class SiteForCookies;
}  // namespace net

namespace embedder_support {

// See ContentBrowserClient::AllowServiceWorker.
content::AllowServiceWorkerResult AllowServiceWorker(
    const GURL& scope,
    const net::SiteForCookies& site_for_cookies,
    const std::optional<url::Origin>& top_frame_origin,
    const blink::StorageKey& storage_key,
    const content_settings::CookieSettings* cookie_settings,
    const HostContentSettingsMap* settings_map);

// See ContentBrowserClient::AllowSharedWorker.
bool AllowSharedWorker(
    const GURL& worker_url,
    const net::SiteForCookies& site_for_cookies,
    const std::optional<url::Origin>& top_frame_origin,
    const blink::StorageKey& storage_key,
    const content_settings::CookieSettings* cookie_settings);

// See ContentBrowserClient::AllowWorkerFileSystem.
bool AllowWorkerFileSystem(
    const GURL& url,
    const content_settings::CookieSettings* cookie_settings,
    const blink::StorageKey& storage_key);

// See ContentBrowserClient::AllowWorkerIndexedDB.
bool AllowWorkerIndexedDB(
    const GURL& url,
    const content_settings::CookieSettings* cookie_settings,
    const blink::StorageKey& storage_key);

// See ContentBrowserClient::AllowWorkerCacheStorage.
bool AllowWorkerCacheStorage(
    const GURL& url,
    const content_settings::CookieSettings* cookie_settings,
    const blink::StorageKey& storage_key);

// See ContentBrowserClient::AllowWorkerWebLocks.
bool AllowWorkerWebLocks(
    const GURL& url,
    const content_settings::CookieSettings* cookie_settings,
    const blink::StorageKey& storage_key);

}  // namespace embedder_support

#endif  // COMPONENTS_EMBEDDER_SUPPORT_CONTENT_SETTINGS_UTILS_H_
