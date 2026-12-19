// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/sync/device_info_sync_service_factory.h"

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile.h"

// vimbrowser: Chrome Sync is removed, so there is no device info service
// (no list of the user's other synced devices).

// static
syncer::DeviceInfoSyncService* DeviceInfoSyncServiceFactory::GetForProfile(
    Profile* profile) {
  return nullptr;
}

// static
DeviceInfoSyncServiceFactory* DeviceInfoSyncServiceFactory::GetInstance() {
  static base::NoDestructor<DeviceInfoSyncServiceFactory> instance;
  return instance.get();
}

DeviceInfoSyncServiceFactory::DeviceInfoSyncServiceFactory()
    : ProfileKeyedServiceFactory("DeviceInfoSyncService",
                                 ProfileSelections::BuildNoProfilesSelected()) {
}

DeviceInfoSyncServiceFactory::~DeviceInfoSyncServiceFactory() = default;

std::unique_ptr<KeyedService>
DeviceInfoSyncServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return nullptr;
}
