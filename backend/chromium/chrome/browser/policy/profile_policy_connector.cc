// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/policy/profile_policy_connector.h"

#include <memory>
#include <utility>

#include "base/check.h"
#include "chrome/browser/policy/chrome_browser_policy_connector.h"
#include "components/policy/core/common/configuration_policy_provider.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_namespace.h"
#include "components/policy/core/common/policy_service_impl.h"
#include "components/policy/core/common/policy_types.h"
#include "components/policy/core/common/schema_registry_tracking_policy_provider.h"

namespace policy {

ProfilePolicyConnector::ProfilePolicyConnector() = default;

ProfilePolicyConnector::~ProfilePolicyConnector() = default;

void ProfilePolicyConnector::Init(
    SchemaRegistry* schema_registry,
    ChromeBrowserPolicyConnector* connector) {
  DCHECK(!policy_service_);

  // The browser shares the platform loader across profile-local schemas.
  if (auto* platform = connector->GetPlatformProvider()) {
    platform_provider_ =
        std::make_unique<SchemaRegistryTrackingPolicyProvider>(platform);
    platform_provider_->Init(schema_registry);
  }
  policy_service_ = std::make_unique<PolicyServiceImpl>(platform_provider_.get());
}

void ProfilePolicyConnector::InitForTesting(
    std::unique_ptr<PolicyService> service) {
  DCHECK(!policy_service_);
  policy_service_ = std::move(service);
}

void ProfilePolicyConnector::OverrideIsManagedForTesting(bool is_managed) {
  managed_for_testing_ = is_managed;
}

void ProfilePolicyConnector::Shutdown() {
  if (platform_provider_) {
    platform_provider_->Shutdown();
  }
}

bool ProfilePolicyConnector::IsManaged() const {
  return managed_for_testing_;
}

bool ProfilePolicyConnector::IsProfilePolicy(const char* policy_key) const {
  const auto* policy = policy_service_->GetPolicies(
      PolicyNamespace(POLICY_DOMAIN_CHROME, "")).Get(policy_key);
  return policy && policy->scope == POLICY_SCOPE_USER;
}

}  // namespace policy
