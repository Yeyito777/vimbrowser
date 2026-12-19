// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_POLICY_PROFILE_POLICY_CONNECTOR_H_
#define CHROME_BROWSER_POLICY_PROFILE_POLICY_CONNECTOR_H_

#include <memory>

#include "components/policy/core/common/policy_service.h"

namespace policy {
class ConfigurationPolicyProvider;
class SchemaRegistry;
class ChromeBrowserPolicyConnector;

// Owns the profile policy service and tracks its extension policy schema.
class ProfilePolicyConnector final {
 public:
  ProfilePolicyConnector();
  ProfilePolicyConnector(const ProfilePolicyConnector&) = delete;
  ProfilePolicyConnector& operator=(const ProfilePolicyConnector&) = delete;
  ~ProfilePolicyConnector();

  void Init(SchemaRegistry* schema_registry,
            ChromeBrowserPolicyConnector* browser_policy_connector);

  void InitForTesting(std::unique_ptr<PolicyService> service);
  void OverrideIsManagedForTesting(bool is_managed);

  void Shutdown();

  // This is never NULL.
  PolicyService* policy_service() const { return policy_service_.get(); }

  // Tests may simulate account management. Platform policies, including
  // per-user OS preferences, do not enroll an individual browser profile.
  bool IsManaged() const;

  // Returns whether the effective policy is scoped to a user.
  bool IsProfilePolicy(const char* policy_key) const;

 private:
  std::unique_ptr<ConfigurationPolicyProvider> platform_provider_;
  std::unique_ptr<PolicyService> policy_service_;

  bool managed_for_testing_ = false;
};
}  // namespace policy

#endif  // CHROME_BROWSER_POLICY_PROFILE_POLICY_CONNECTOR_H_
