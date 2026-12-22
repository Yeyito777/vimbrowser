// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/policy/profile_policy_connector.h"

#include <memory>
#include <utility>

#include "base/check.h"
#include "chrome/browser/policy/chrome_browser_policy_connector.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_namespace.h"
#include "components/policy/core/common/policy_types.h"

namespace policy {

ProfilePolicyConnector::ProfilePolicyConnector() = default;

ProfilePolicyConnector::~ProfilePolicyConnector() = default;

void ProfilePolicyConnector::Init(ChromeBrowserPolicyConnector* connector) {
  DCHECK(!policy_service_);
  // Desktop profiles all observe the same platform snapshot. Never copy or
  // reapply policies through a second provider when creating a profile.
  policy_service_ = connector->GetPolicyService();
}

void ProfilePolicyConnector::InitForTesting(
    std::unique_ptr<PolicyService> service) {
  DCHECK(!policy_service_);
  service_for_testing_ = std::move(service);
  policy_service_ = service_for_testing_.get();
}

void ProfilePolicyConnector::OverrideIsManagedForTesting(bool is_managed) {
  managed_for_testing_ = is_managed;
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
