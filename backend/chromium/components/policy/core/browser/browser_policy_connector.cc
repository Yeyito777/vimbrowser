// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/policy/core/browser/browser_policy_connector.h"

#include <stddef.h>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_is_test.h"
#include "components/policy/core/common/chrome_schema.h"
#include "components/policy/core/common/configuration_policy_provider.h"
#include "components/policy/core/common/policy_namespace.h"
#include "components/policy/core/common/policy_service.h"
#include "components/policy/core/common/policy_service_impl.h"
#include "ui/base/resource/resource_bundle.h"

namespace policy {

namespace {

// Used in BrowserPolicyConnector::SetPolicyProviderForTesting.
bool g_created_policy_service = false;
ConfigurationPolicyProvider* g_testing_provider = nullptr;
PolicyService* g_testing_policy_service = nullptr;

}  // namespace

BrowserPolicyConnector::BrowserPolicyConnector(
    const HandlerListFactory& handler_list_factory) {
  // Initialize the SchemaRegistry with the Chrome schema before creating any
  // of the policy providers in subclasses.
  const Schema& chrome_schema = policy::GetChromeSchema();
  handler_list_ = handler_list_factory.Run(chrome_schema);
  schema_registry_.RegisterComponent(
      PolicyNamespace(POLICY_DOMAIN_CHROME, std::string()), chrome_schema);
#if BUILDFLAG(ENABLE_EXTENSIONS)
  schema_registry_.RegisterComponent(
      PolicyNamespace(POLICY_DOMAIN_EXTENSION_INSTALL, std::string()),
      extension_install_policy_schema_);
#endif
}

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

const Schema& BrowserPolicyConnector::GetChromeSchema() const {
  return policy::GetChromeSchema();
}

const Schema& BrowserPolicyConnector::GetExtensionInstallPolicySchema()
    const {
  return extension_install_policy_schema_;
}

CombinedSchemaRegistry* BrowserPolicyConnector::GetSchemaRegistry() {
  return &schema_registry_;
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
    provider->Init(GetSchemaRegistry());
  }
  g_created_policy_service = true;
  policy_service_ = std::make_unique<PolicyServiceImpl>(provider);
  return policy_service_.get();
}

const ConfigurationPolicyHandlerList*
BrowserPolicyConnector::GetHandlerList() const {
  return handler_list_.get();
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
