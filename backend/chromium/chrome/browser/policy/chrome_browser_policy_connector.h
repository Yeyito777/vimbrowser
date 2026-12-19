// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_POLICY_CHROME_BROWSER_POLICY_CONNECTOR_H_
#define CHROME_BROWSER_POLICY_CHROME_BROWSER_POLICY_CONNECTOR_H_

#include <memory>
#include <string>

#include "base/files/file_path.h"
#include "build/build_config.h"
#include "components/policy/core/browser/browser_policy_connector.h"
#include "components/policy/core/common/policy_service.h"

#if BUILDFLAG(IS_MAC)
#include "base/apple/scoped_cftyperef.h"
#endif

namespace policy {
class ConfigurationPolicyProvider;

// Installs desktop policies from the platform configured through CEF.
class ChromeBrowserPolicyConnector : public BrowserPolicyConnector {
 public:
  ChromeBrowserPolicyConnector();
  ChromeBrowserPolicyConnector(const ChromeBrowserPolicyConnector&) = delete;
  ChromeBrowserPolicyConnector& operator=(const ChromeBrowserPolicyConnector&) =
      delete;
  ~ChromeBrowserPolicyConnector() override;

  using BrowserPolicyConnector::OnResourceBundleCreated;

  bool HasMachineLevelPolicies();

  // Used by --refresh-platform-policy.
  void RefreshPlatformPolicies();

  // Enable platform policy support with the specified retrieval |id|. Support
  // is disabled by default, and if |id| is empty.
  // On Windows, this is a registry key like "SOFTWARE\\Policies\\Google\\Chrome".
  // On MacOS, this is a bundle ID like "com.google.Chrome".
  // On Linux, this is a directory path like "/etc/opt/chrome/policies".
  static void EnablePlatformPolicySupport(const std::string& id);

  // Platform-specific retrieval of the policy ID value.
#if BUILDFLAG(IS_MAC)
  // Replaces all direct usage of CFSTR("com.google.Chrome").
  static base::apple::ScopedCFTypeRef<CFStringRef> GetBundleId();
#elif BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_ANDROID)
  // Replaces all direct usage of chrome::DIR_POLICY_FILES.
  static bool GetDirPolicyFilesPath(base::FilePath* path);
#endif

 private:
  std::unique_ptr<ConfigurationPolicyProvider> CreatePlatformProvider() override;
};

}  // namespace policy

#endif  // CHROME_BROWSER_POLICY_CHROME_BROWSER_POLICY_CONNECTOR_H_
