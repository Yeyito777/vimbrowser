// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_WEBID_GOOGLE_LOGIN_STATUS_WATCHER_H_
#define CHROME_BROWSER_WEBID_GOOGLE_LOGIN_STATUS_WATCHER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/timer/timer.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "net/base/backoff_entry.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"

namespace content {
class BrowserContext;
}

namespace network {
class SimpleURLLoader;
}

// Asks Google which accounts are signed in on the web whenever its sign-in
// cookie changes, and reports whether there is one. FedCM uses that as Google's
// login status.
class GoogleLoginStatusWatcher : public network::mojom::CookieChangeListener {
 public:
  using StatusCallback = base::RepeatingCallback<void(bool logged_in)>;

  GoogleLoginStatusWatcher(content::BrowserContext& context,
                           StatusCallback callback);
  GoogleLoginStatusWatcher(const GoogleLoginStatusWatcher&) = delete;
  GoogleLoginStatusWatcher& operator=(const GoogleLoginStatusWatcher&) = delete;
  ~GoogleLoginStatusWatcher() override;

 private:
  void Listen();

  // network::mojom::CookieChangeListener:
  void OnCookieChange(const net::CookieChangeInfo& change) override;

  void StartRequest();
  void Fetch();
  void OnResponse(std::optional<std::string> body);
  void RetryLater();
  void Finish();

  const raw_ref<content::BrowserContext> context_;
  const StatusCallback callback_;
  mojo::Receiver<network::mojom::CookieChangeListener> receiver_{this};

  // One request at a time, with its retries.
  bool request_pending_ = false;
  bool changed_during_request_ = false;
  bool malformed_response_ = false;
  int attempts_ = 0;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  net::BackoffEntry backoff_;
  base::OneShotTimer retry_timer_;
};

#endif  // CHROME_BROWSER_WEBID_GOOGLE_LOGIN_STATUS_WATCHER_H_
