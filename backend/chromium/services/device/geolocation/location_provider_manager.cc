// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/device/geolocation/location_provider_manager.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "components/device_event_log/device_event_log.h"
#include "services/device/geolocation/network_location_provider.h"
#include "services/device/geolocation/wifi_polling_policy.h"
#include "services/device/public/cpp/geolocation/geoposition.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

namespace device {

LocationProviderManager::LocationProviderManager(
    GeolocationSystemPermissionManager* geolocation_system_permission_manager,
    const scoped_refptr<network::SharedURLLoaderFactory>& url_loader_factory,
    const std::string& api_key,
    std::unique_ptr<PositionCache> position_cache)
    : geolocation_system_permission_manager_(
          geolocation_system_permission_manager),
      url_loader_factory_(url_loader_factory),
      api_key_(api_key),
      position_cache_(std::move(position_cache)) {}

LocationProviderManager::~LocationProviderManager() {
  // Release the global wifi polling policy state.
  WifiPollingPolicy::Shutdown();
}

void LocationProviderManager::OnPermissionGranted() {
  is_permission_granted_ = true;

  if (network_location_provider_) {
    network_location_provider_->OnPermissionGranted();
  }

  if (platform_location_provider_) {
    platform_location_provider_->OnPermissionGranted();
  }
}

void LocationProviderManager::StartProvider(bool enable_high_accuracy) {
  // Ensure a provider is created successfully before starting.
  if (!InitializeProvider()) {
    // If no location providers are available, report a "Position Unavailable"
    // error.
    location_update_callback_.Run(
        this, mojom::GeopositionResult::NewError(mojom::GeopositionError::New(
                  mojom::GeopositionErrorCode::kPositionUnavailable, "", "")));
    return;
  }
  enable_high_accuracy_ = enable_high_accuracy;
  if (use_platform_provider_) {
    platform_location_provider_->StartProvider(enable_high_accuracy_);
  } else {
    network_location_provider_->StartProvider(enable_high_accuracy_);
  }
}

void LocationProviderManager::StopProvider() {
  // Drop the providers so that future starts use fresh locations from newly
  // constructed ones, and the preferred one again.
  network_location_provider_.reset();
  platform_location_provider_.reset();
  use_platform_provider_ = BUILDFLAG(IS_MAC);
}

void LocationProviderManager::RegisterProvider(LocationProvider& provider) {
  provider.SetUpdateCallback(base::BindRepeating(
      &LocationProviderManager::OnLocationUpdate, base::Unretained(this)));
  if (is_permission_granted_) {
    provider.OnPermissionGranted();
  }
}

bool LocationProviderManager::InitializeProvider() {
  if (network_location_provider_ || platform_location_provider_) {
    return true;
  }

  if (use_platform_provider_) {
    platform_location_provider_ = NewSystemLocationProvider();
    if (!platform_location_provider_) {
      return false;
    }
    RegisterProvider(*platform_location_provider_);
    return true;
  }

  if (!url_loader_factory_) {
    return false;
  }
  network_location_provider_ = NewNetworkLocationProvider();
  RegisterProvider(*network_location_provider_);
  return true;
}

void LocationProviderManager::OnLocationUpdate(
    const LocationProvider* provider,
    mojom::GeopositionResultPtr new_result) {
  DCHECK(new_result);
  DCHECK(new_result->is_error() ||
         new_result->is_position() &&
             ValidateGeoposition(*new_result->get_position()));

  if (use_platform_provider_ && new_result->is_error()) {
    GEOLOCATION_LOG(DEBUG) << "The system location provider reports error "
                           << static_cast<int>(
                                  new_result->get_error()->error_code);
    if (new_result->get_error()->error_code ==
        mojom::GeopositionErrorCode::kWifiDisabled) {
      use_platform_provider_ = false;
      platform_location_provider_->StopProvider();
      platform_location_provider_.reset();
      network_location_provider_ = NewNetworkLocationProvider();
      RegisterProvider(*network_location_provider_);
      network_location_provider_->StartProvider(enable_high_accuracy_);
      // Skip location update and wait for the network location provider to
      // provide an update.
      return;
    }
  }

  location_update_callback_.Run(this, std::move(new_result));
}

void LocationProviderManager::SetUpdateCallback(
    const LocationProviderUpdateCallback& callback) {
  DCHECK(!callback.is_null());
  location_update_callback_ = callback;
}

std::unique_ptr<LocationProvider>
LocationProviderManager::NewNetworkLocationProvider() {
  DCHECK(url_loader_factory_);
  return std::make_unique<NetworkLocationProvider>(
      url_loader_factory_, api_key_, position_cache_.get());
}

std::unique_ptr<LocationProvider>
LocationProviderManager::NewSystemLocationProvider() {
#if BUILDFLAG(IS_MAC)
  CHECK(geolocation_system_permission_manager_);
  return device::NewSystemLocationProvider(
      geolocation_system_permission_manager_->GetSystemGeolocationSource());
#else
  return nullptr;
#endif
}

}  // namespace device
