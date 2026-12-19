// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/policy/schema_registry_service.h"

#include <memory>

#include "components/policy/core/common/policy_namespace.h"
#include "components/policy/core/common/schema.h"
#include "components/policy/core/common/schema_registry.h"

namespace policy {

SchemaRegistryService::SchemaRegistryService(
    const Schema& chrome_schema,
    CombinedSchemaRegistry* global_registry)
    : registry_(std::make_unique<SchemaRegistry>()) {
  if (chrome_schema.valid()) {
    registry_->RegisterComponent(
        PolicyNamespace(POLICY_DOMAIN_CHROME, std::string()), chrome_schema);
  }
  registry_->SetDomainReady(POLICY_DOMAIN_CHROME);
  if (global_registry)
    global_registry->Track(registry_.get());
}

SchemaRegistryService::~SchemaRegistryService() = default;

}  // namespace policy
