// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/policy/core/browser/browser_policy_connector.h"

#include <stddef.h>

#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_is_test.h"
#include "components/policy/core/browser/configuration_policy_pref_store.h"
#include "components/policy/core/common/chrome_schema.h"
#include "components/policy/core/common/configuration_policy_provider.h"
#include "components/policy/core/common/policy_service.h"
#include "components/policy/core/common/policy_service_impl.h"
#include "components/prefs/pref_service_factory.h"
#include "ui/base/resource/resource_bundle.h"

namespace policy {

namespace {

// Used in BrowserPolicyConnector::SetPolicyProviderForTesting.
bool g_created_policy_service = false;
ConfigurationPolicyProvider* g_testing_provider = nullptr;
PolicyService* g_testing_policy_service = nullptr;

}  // namespace

BrowserPolicyConnector::BrowserPolicyConnector(
    HandlerListFactory handler_list_factory)
    : handler_list_factory_(handler_list_factory) {}

BrowserPolicyConnector::~BrowserPolicyConnector() {
  if (is_initialized()) {
    // Early startup failure may bypass BrowserProcessImpl::StartTearDown().
    Shutdown();
  }
}

void BrowserPolicyConnector::Shutdown() {
  is_initialized_ = false;
  if (auto* provider = GetPlatformProvider()) {
    provider->Shutdown();
  }
  // Drop g_testing_provider so that tests executed with --single-process-tests
  // can call SetPolicyProviderForTesting() again. It is still owned by the
  // test.
  g_testing_provider = nullptr;
  g_created_policy_service = false;
}

PolicyService* BrowserPolicyConnector::GetPolicyService() {
  if (g_testing_policy_service)
    return g_testing_policy_service;

  if (policy_service_)
    return policy_service_.get();

  DCHECK(!is_initialized_);
  is_initialized_ = true;

  if (!g_testing_provider) {
    platform_provider_ = CreatePlatformProvider();
  }
  auto* provider = GetPlatformProvider();
  if (provider) {
    provider->Init();
  }
  g_created_policy_service = true;
  policy_service_ = std::make_unique<PolicyServiceImpl>(provider);
  return policy_service_.get();
}

void BrowserPolicyConnector::AttachPolicyStores(PrefServiceFactory* factory,
                                                PolicyService* service) {
  CHECK(service);
  const bool shared = service == policy_service_.get();
  if (shared && !GetPlatformProvider()) {
    // CEF did not opt into platform policy. This service cannot receive any
    // future updates. Avoid constructing the policy schema and handler graph.
    return;
  }
  if (!handler_list_) {
    handler_list_ = handler_list_factory_(policy::GetChromeSchema());
  }
  auto make_store = [&](PolicyLevel level) {
    return base::MakeRefCounted<ConfigurationPolicyPrefStore>(
        this, service, handler_list_.get(), level);
  };
  if (!shared) {
    // Tests may inject distinct policy services for individual profiles.
    CHECK_IS_TEST();
    factory->set_managed_prefs(make_store(POLICY_LEVEL_MANDATORY));
    factory->set_recommended_prefs(make_store(POLICY_LEVEL_RECOMMENDED));
    return;
  }
  if (!managed_prefs_) {
    managed_prefs_ = make_store(POLICY_LEVEL_MANDATORY);
    recommended_prefs_ = make_store(POLICY_LEVEL_RECOMMENDED);
  }
  factory->set_managed_prefs(managed_prefs_);
  factory->set_recommended_prefs(recommended_prefs_);
}

// static
void BrowserPolicyConnector::SetPolicyProviderForTesting(
    ConfigurationPolicyProvider* provider) {
  // If this function is used by a test then it must be called before the
  // browser is created, and GetPolicyService() gets called.
  CHECK(!g_created_policy_service);
  g_testing_provider = provider;
}

// static
void BrowserPolicyConnector::SetPolicyServiceForTesting(
    PolicyService* policy_service) {
  g_testing_policy_service = policy_service;
}

void BrowserPolicyConnector::NotifyWhenResourceBundleReady(
    base::OnceClosure closure) {
  DCHECK(!ui::ResourceBundle::HasSharedInstance());
  resource_bundle_callbacks_.push_back(std::move(closure));
}

ConfigurationPolicyProvider* BrowserPolicyConnector::GetPlatformProvider() {
  if (g_testing_provider) {
    CHECK_IS_TEST();
    return g_testing_provider;
  }
  return platform_provider_.get();
}

void BrowserPolicyConnector::OnResourceBundleCreated() {
  std::vector<base::OnceClosure> resource_bundle_callbacks;
  std::swap(resource_bundle_callbacks, resource_bundle_callbacks_);
  for (auto& closure : resource_bundle_callbacks)
    std::move(closure).Run();
}

}  // namespace policy
