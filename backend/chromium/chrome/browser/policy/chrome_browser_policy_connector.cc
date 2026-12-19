// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/policy/chrome_browser_policy_connector.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/task/thread_pool.h"
#include "build/branding_buildflags.h"
#include "build/build_config.h"
#include "cef/libcef/features/features.h"
#include "chrome/browser/policy/configuration_policy_handler_list_factory.h"
#include "chrome/common/chrome_paths.h"
#include "components/policy/core/common/async_policy_provider.h"
#include "components/policy/core/common/configuration_policy_provider.h"
#include "components/policy/core/common/policy_bundle.h"
#include "components/policy/core/common/policy_types.h"

#if BUILDFLAG(IS_MAC)
#include <CoreFoundation/CoreFoundation.h>

#include "base/apple/foundation_util.h"
#include "base/strings/sys_string_conversions.h"
#include "chrome/browser/enterprise/browser_management/management_service_factory.h"
#include "components/policy/core/common/policy_loader_mac.h"
#include "components/policy/core/common/preferences_mac.h"
#else
#include "components/policy/core/common/config_dir_policy_loader.h"
#endif

namespace policy {
namespace {

std::string* PlatformPolicyId() {
  static base::NoDestructor<std::string> id;
  return id.get();
}
}  // namespace

ChromeBrowserPolicyConnector::ChromeBrowserPolicyConnector()
    : BrowserPolicyConnector(base::BindRepeating(&BuildHandlerList)) {}

ChromeBrowserPolicyConnector::~ChromeBrowserPolicyConnector() = default;

bool ChromeBrowserPolicyConnector::HasMachineLevelPolicies() {
  auto* provider = GetPlatformProvider();
  if (!provider || !provider->is_active()) {
    return false;
  }
  for (const auto& [ns, policies] : provider->policies()) {
    if (!policies.empty()) {
      return true;
    }
  }
  return false;
}

void ChromeBrowserPolicyConnector::RefreshPlatformPolicies() {
  if (ConfigurationPolicyProvider* platform_provider = GetPlatformProvider()) {
    platform_provider->RefreshPolicies(policy::PolicyFetchReason::kUserRequest);
  }
}

// static
void ChromeBrowserPolicyConnector::EnablePlatformPolicySupport(
    const std::string& id) {
  *PlatformPolicyId() = id;
}

#if BUILDFLAG(IS_MAC)

// static
base::apple::ScopedCFTypeRef<CFStringRef>
ChromeBrowserPolicyConnector::GetBundleId() {
#if BUILDFLAG(ENABLE_CEF)
  const std::string& policy_id = *PlatformPolicyId();
  if (policy_id.empty()) {
    return base::apple::ScopedCFTypeRef<CFStringRef>();
  }

  return base::SysUTF8ToCFStringRef(policy_id);
#elif BUILDFLAG(GOOGLE_CHROME_BRANDING)
  // Explicitly access the "com.google.Chrome" bundle ID, no matter what this
  // app's bundle ID actually is. All channels of Chrome should obey the same
  // policies.
  return CFSTR("com.google.Chrome");
#else
  return base::SysUTF8ToCFStringRef(base::apple::BaseBundleID());
#endif
}

#elif BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_ANDROID)

// static
bool ChromeBrowserPolicyConnector::GetDirPolicyFilesPath(base::FilePath* path) {
#if BUILDFLAG(ENABLE_CEF)
  const std::string& policy_id = *PlatformPolicyId();
  if (policy_id.empty()) {
    return false;
  }

  base::FilePath policy_path(policy_id);
  if (!policy_path.IsAbsolute()) {
    return false;
  }

  *path = policy_path;
  return true;
#else
  return base::PathService::Get(chrome::DIR_POLICY_FILES, path);
#endif
}

#endif  // BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_ANDROID)

std::unique_ptr<ConfigurationPolicyProvider>
ChromeBrowserPolicyConnector::CreatePlatformProvider() {
#if BUILDFLAG(IS_MAC)
  base::apple::ScopedCFTypeRef<CFStringRef> bundle_id_scoper(GetBundleId());
  CFStringRef bundle_id = bundle_id_scoper.get();
  if (!bundle_id) {
    return nullptr;
  }
  auto loader = std::make_unique<PolicyLoaderMac>(
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::BEST_EFFORT}),
      ManagementServiceFactory::GetForPlatform(),
      PolicyLoaderMac::GetManagedPolicyPath(bundle_id),
      std::make_unique<MacPreferences>(), bundle_id);
  return std::make_unique<AsyncPolicyProvider>(GetSchemaRegistry(),
                                               std::move(loader));
#elif BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_ANDROID) && !BUILDFLAG(IS_CHROMEOS)
  base::FilePath config_dir_path;
  if (GetDirPolicyFilesPath(&config_dir_path)) {
    auto loader = std::make_unique<ConfigDirPolicyLoader>(
        base::ThreadPool::CreateSequencedTaskRunner(
            {base::MayBlock(), base::TaskPriority::BEST_EFFORT}),
        config_dir_path, POLICY_SCOPE_MACHINE);
    return std::make_unique<AsyncPolicyProvider>(GetSchemaRegistry(),
                                                 std::move(loader));
  } else {
    return nullptr;
  }
#else
  return nullptr;
#endif
}

}  // namespace policy
