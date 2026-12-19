// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: Chrome Browser Cloud Management (machine enrollment, cloud
// policy fetching, cloud reporting, device-trust keys, client-certificate
// provisioning, remote commands) is not built. In a non-Google-branded build
// it was already disabled unless --enable-chrome-browser-cloud-management was
// passed. This stub behaves like the real controller with CBCM disabled: no
// machine-level cloud policy manager, no reporting, no key manager and no
// certificate provisioning service. Platform (file) policy is unaffected.

#include "components/enterprise/browser/controller/chrome_browser_cloud_management_controller.h"

#include <utility>

#include "base/functional/callback.h"
#include "components/policy/core/common/cloud/machine_level_user_cloud_policy_manager.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

namespace policy {

ChromeBrowserCloudManagementController::ChromeBrowserCloudManagementController(
    std::unique_ptr<ChromeBrowserCloudManagementController::Delegate>
        delegate)
    : delegate_(std::move(delegate)) {}

ChromeBrowserCloudManagementController::
    ~ChromeBrowserCloudManagementController() = default;

// static
bool ChromeBrowserCloudManagementController::IsEnabled() {
  return false;
}

std::unique_ptr<MachineLevelUserCloudPolicyManager>
ChromeBrowserCloudManagementController::CreatePolicyManager(
    ConfigurationPolicyProvider* platform_provider) {
  return nullptr;
}

void ChromeBrowserCloudManagementController::DeferrableCreatePolicyManager(
    ConfigurationPolicyProvider* platform_provider,
    base::OnceCallback<
        void(std::unique_ptr<MachineLevelUserCloudPolicyManager>)> callback) {
  std::move(callback).Run(nullptr);
}

void ChromeBrowserCloudManagementController::Init(
    PrefService* local_state,
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory) {}

void ChromeBrowserCloudManagementController::MaybeInit(
    PrefService* local_state,
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory) {}

void ChromeBrowserCloudManagementController::
    MaybeStartExtensionInstallPolicyInvalidator() {}

bool ChromeBrowserCloudManagementController::
    WaitUntilPolicyEnrollmentFinished() {
  return true;
}

void ChromeBrowserCloudManagementController::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void ChromeBrowserCloudManagementController::RemoveObserver(
    Observer* observer) {
  observers_.RemoveObserver(observer);
}

bool ChromeBrowserCloudManagementController::
    IsEnterpriseStartupDialogShowing() {
  return false;
}

void ChromeBrowserCloudManagementController::UnenrollBrowser(
    bool delete_dm_token) {}

void ChromeBrowserCloudManagementController::OnClientError(
    CloudPolicyClient* client) {}

void ChromeBrowserCloudManagementController::OnServiceAccountSet(
    CloudPolicyClient* client,
    const std::string& account_email) {}

void ChromeBrowserCloudManagementController::ShutDown() {
  for (auto& observer : observers_) {
    observer.OnShutdown();
  }
}

enterprise_connectors::DeviceTrustKeyManager*
ChromeBrowserCloudManagementController::GetDeviceTrustKeyManager() {
  return nullptr;
}

client_certificates::CertificateProvisioningService*
ChromeBrowserCloudManagementController::GetCertificateProvisioningService() {
  return nullptr;
}

void ChromeBrowserCloudManagementController::SetGaiaURLLoaderFactory(
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory) {}

void ChromeBrowserCloudManagementController::NotifyPolicyRegisterFinished(
    bool succeeded) {}
void ChromeBrowserCloudManagementController::NotifyBrowserUnenrolled(
    bool succeeded) {}
void ChromeBrowserCloudManagementController::NotifyCloudReportingLaunched() {}
void ChromeBrowserCloudManagementController::NotifyShutdown() {}

}  // namespace policy
