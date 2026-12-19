// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/sync/session_sync_service_factory.h"

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile.h"

// vimbrowser: Chrome Sync is removed, so there are no synced (foreign)
// sessions and no SessionSyncService.

// static
sync_sessions::SessionSyncService* SessionSyncServiceFactory::GetForProfile(
    Profile* profile) {
  return nullptr;
}

// static
SessionSyncServiceFactory* SessionSyncServiceFactory::GetInstance() {
  static base::NoDestructor<SessionSyncServiceFactory> instance;
  return instance.get();
}

SessionSyncServiceFactory::SessionSyncServiceFactory()
    : ProfileKeyedServiceFactory("SessionSyncService",
                                 ProfileSelections::BuildNoProfilesSelected()) {
}

SessionSyncServiceFactory::~SessionSyncServiceFactory() = default;

std::unique_ptr<KeyedService>
SessionSyncServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return nullptr;
}
