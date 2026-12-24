// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/enterprise/browser_management/browser_management_service.h"

#include <memory>
#include <vector>

#include "chrome/browser/enterprise/browser_management/browser_management_status_provider.h"

namespace policy {

namespace {

std::vector<std::unique_ptr<ManagementStatusProvider>>
GetManagementStatusProviders() {
  std::vector<std::unique_ptr<ManagementStatusProvider>> providers;
  providers.emplace_back(
      std::make_unique<LocalBrowserManagementStatusProvider>());
  return providers;
}

}  // namespace

BrowserManagementService::BrowserManagementService()
    : ManagementService(GetManagementStatusProviders()) {}

BrowserManagementService::~BrowserManagementService() = default;

}  // namespace policy
