// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_SYNC_SYNC_SERVICE_FACTORY_H_
#define CHROME_BROWSER_SYNC_SYNC_SERVICE_FACTORY_H_

#include <memory>
#include <vector>

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"

class Profile;

namespace syncer {
class SyncService;
}  // namespace syncer

// vimbrowser: Chrome Sync is removed. The factory builds no service, so
// GetForProfile() always returns null (as Chrome does with --disable-sync).
class SyncServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns the SyncService for the given profile: always null.
  static syncer::SyncService* GetForProfile(Profile* profile);

  SyncServiceFactory(const SyncServiceFactory&) = delete;
  SyncServiceFactory& operator=(const SyncServiceFactory&) = delete;

  // Returns whether a SyncService has already been created: always false.
  static bool HasSyncService(Profile* profile);

  // Whether sync is configurable by the user: always false.
  static bool IsSyncAllowed(Profile* profile);

  static SyncServiceFactory* GetInstance();

  // The SyncServices of all loaded profiles: always empty.
  static std::vector<const syncer::SyncService*> GetAllSyncServices();

 private:
  friend base::NoDestructor<SyncServiceFactory>;

  SyncServiceFactory();
  ~SyncServiceFactory() override;

  // BrowserContextKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  bool ServiceIsNULLWhileTesting() const override;
};

#endif  // CHROME_BROWSER_SYNC_SYNC_SERVICE_FACTORY_H_
