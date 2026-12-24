// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/background_sync/background_sync_controller_factory.h"

#include <memory>

#include "base/no_destructor.h"
#include "chrome/browser/profiles/keep_alive/profile_keep_alive_types.h"
#include "chrome/browser/profiles/keep_alive/scoped_profile_keep_alive.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_selections.h"
#include "components/keep_alive_registry/keep_alive_registry.h"
#include "components/keep_alive_registry/keep_alive_types.h"
#include "components/keep_alive_registry/scoped_keep_alive.h"
#include "content/public/browser/background_sync_controller.h"
#include "content/public/browser/browser_thread.h"

namespace {

class EventKeepAlive final
    : public content::BackgroundSyncController::BackgroundSyncEventKeepAlive {
 public:
  explicit EventKeepAlive(Profile* profile) {
    keepalive_ = std::unique_ptr<ScopedKeepAlive,
                                 content::BrowserThread::DeleteOnUIThread>(
        new ScopedKeepAlive(KeepAliveOrigin::BACKGROUND_SYNC,
                            KeepAliveRestartOption::DISABLED));
    if (!profile->IsOffTheRecord()) {
      // TODO(crbug.com/40159237): Remove this guard when OTR profiles become
      // refcounted and support ScopedProfileKeepAlive.
      profile_keepalive_ =
          std::unique_ptr<ScopedProfileKeepAlive,
                          content::BrowserThread::DeleteOnUIThread>(
              new ScopedProfileKeepAlive(
                  profile, ProfileKeepAliveOrigin::kBackgroundSync));
    }
  }

 private:
  std::unique_ptr<ScopedKeepAlive, content::BrowserThread::DeleteOnUIThread>
      keepalive_;
  std::unique_ptr<ScopedProfileKeepAlive,
                  content::BrowserThread::DeleteOnUIThread>
      profile_keepalive_;
};

class ChromeBackgroundSyncController final
    : public content::BackgroundSyncController {
 public:
  std::unique_ptr<BackgroundSyncEventKeepAlive>
  CreateBackgroundSyncEventKeepAlive(
      content::BrowserContext& context) override {
    if (KeepAliveRegistry::GetInstance()->IsShuttingDown()) {
      return nullptr;
    }
    return std::make_unique<EventKeepAlive>(
        Profile::FromBrowserContext(&context));
  }
};

}  // namespace

content::BackgroundSyncController* GetBackgroundSyncControllerForProfile(
    Profile* profile) {
  static const base::NoDestructor<ProfileSelections> selections(
      ProfileSelections::Builder()
          .WithRegular(ProfileSelection::kOwnInstance)
          .WithGuest(ProfileSelection::kOwnInstance)
          .WithAshInternals(ProfileSelection::kOwnInstance)
          .Build());
  if (!selections->ApplyProfileSelection(profile)) {
    return nullptr;
  }
  static base::NoDestructor<ChromeBackgroundSyncController> controller;
  return controller.get();
}
