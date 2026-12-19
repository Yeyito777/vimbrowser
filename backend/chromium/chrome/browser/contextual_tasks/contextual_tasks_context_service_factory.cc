// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/contextual_tasks/contextual_tasks_context_service_factory.h"

#include "base/feature_list.h"
#include "chrome/browser/contextual_tasks/contextual_tasks_context_service.h"
#include "chrome/browser/contextual_tasks/contextual_tasks_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/contextual_tasks/public/contextual_tasks_service.h"
#include "components/contextual_tasks/public/features.h"

namespace contextual_tasks {

// static
ContextualTasksContextService*
ContextualTasksContextServiceFactory::GetForProfile(Profile* profile) {
  return static_cast<ContextualTasksContextService*>(
      GetInstance()->GetServiceForBrowserContext(profile, true));
}

// static
ContextualTasksContextServiceFactory*
ContextualTasksContextServiceFactory::GetInstance() {
  static base::NoDestructor<ContextualTasksContextServiceFactory> instance;
  return instance.get();
}

ContextualTasksContextServiceFactory::ContextualTasksContextServiceFactory()
    : ProfileKeyedServiceFactory(
          "ContextualTasksContextService",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOriginalOnly)
              .WithGuest(ProfileSelection::kOriginalOnly)
              .Build()) {
}

ContextualTasksContextServiceFactory::~ContextualTasksContextServiceFactory() =
    default;

std::unique_ptr<KeyedService>
ContextualTasksContextServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  // vimbrowser: embeddings-based tab selection is not built.
  return nullptr;
}

}  // namespace contextual_tasks
