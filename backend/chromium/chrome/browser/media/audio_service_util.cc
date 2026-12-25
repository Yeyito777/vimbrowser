// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/media/audio_service_util.h"

#include <optional>
#include <string>

#include "base/feature_list.h"
#include "base/values.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/policy/chrome_browser_policy_connector.h"
#include "components/policy/core/common/policy_map.h"
#include "components/policy/core/common/policy_namespace.h"
#include "components/policy/core/common/policy_service.h"
#include "components/policy/policy_constants.h"
#include "content/public/common/content_features.h"

namespace {

const base::Value* GetPolicy(const char* policy_name) {
  const policy::PolicyMap& policies =
      g_browser_process->browser_policy_connector()
          ->GetPolicyService()
          ->GetPolicies(policy::PolicyNamespace(policy::POLICY_DOMAIN_CHROME,
                                                std::string()));
  return policies.GetValue(policy_name, base::Value::Type::BOOLEAN);
}

bool GetPolicyOrFeature(const char* policy_name, const base::Feature& feature) {
  const base::Value* value = GetPolicy(policy_name);
  return value ? value->GetBool() : base::FeatureList::IsEnabled(feature);
}

}  // namespace

bool IsAudioServiceSandboxEnabled() {
  return GetPolicyOrFeature(policy::key::kAudioSandboxEnabled,
                            features::kAudioServiceSandbox);
}
