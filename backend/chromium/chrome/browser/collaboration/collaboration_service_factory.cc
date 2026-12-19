// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/collaboration/collaboration_service_factory.h"

#include <memory>

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile.h"
#include "components/collaboration/internal/empty_collaboration_service.h"
#include "content/public/browser/browser_context.h"

namespace collaboration {

// static
CollaborationServiceFactory* CollaborationServiceFactory::GetInstance() {
  static base::NoDestructor<CollaborationServiceFactory> instance;
  return instance.get();
}

// static
CollaborationService* CollaborationServiceFactory::GetForProfile(
    Profile* profile) {
  CHECK(profile);
  return static_cast<CollaborationService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

CollaborationServiceFactory::CollaborationServiceFactory()
    : ProfileKeyedServiceFactory(
          "CollaborationService",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOwnInstance)
              // TODO(crbug.com/41488885): Check if this service is needed for
              // Ash Internals.
              .WithAshInternals(ProfileSelection::kOwnInstance)
              .Build()) {}

CollaborationServiceFactory::~CollaborationServiceFactory() = default;

std::unique_ptr<KeyedService>
CollaborationServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  // vimbrowser: no shared tab groups, so collaboration is always empty.
  return std::make_unique<EmptyCollaborationService>();
}

}  // namespace collaboration
