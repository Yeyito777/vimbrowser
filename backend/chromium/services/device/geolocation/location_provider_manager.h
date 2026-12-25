// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_DEVICE_GEOLOCATION_LOCATION_PROVIDER_MANAGER_H_
#define SERVICES_DEVICE_GEOLOCATION_LOCATION_PROVIDER_MANAGER_H_

#include <memory>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "services/device/geolocation/geolocation_provider_impl.h"
#include "services/device/geolocation/network_location_provider.h"
#include "services/device/geolocation/position_cache.h"
#include "services/device/public/cpp/geolocation/location_provider.h"
#include "services/device/public/mojom/geoposition.mojom.h"

namespace network {
class SharedURLLoaderFactory;
}

namespace device {

class GeolocationSystemPermissionManager;

// Runs the network location provider, on macOS after the system one: that one
// answers until it reports that Wi-Fi is off, then the network provider takes
// over until the next StopProvider().
class LocationProviderManager : public LocationProvider {
 public:
  LocationProviderManager(
      GeolocationSystemPermissionManager* geolocation_system_permission_manager,
      const scoped_refptr<network::SharedURLLoaderFactory>& url_loader_factory,
      const std::string& api_key,
      std::unique_ptr<PositionCache> position_cache);
  LocationProviderManager(const LocationProviderManager&) = delete;
  LocationProviderManager& operator=(const LocationProviderManager&) = delete;
  ~LocationProviderManager() override;

  // LocationProvider implementation.
  void SetUpdateCallback(
      const LocationProviderUpdateCallback& callback) override;
  void StartProvider(bool enable_high_accuracy) override;
  void StopProvider() override;
  void OnPermissionGranted() override;

 private:
  void RegisterProvider(LocationProvider& provider);

  // Creates and registers the provider to use unless there is one already.
  // Returns false if there is none.
  bool InitializeProvider();

  std::unique_ptr<LocationProvider> NewNetworkLocationProvider();
  std::unique_ptr<LocationProvider> NewSystemLocationProvider();

  // Gets called when a provider has a new position.
  void OnLocationUpdate(const LocationProvider* provider,
                        mojom::GeopositionResultPtr new_result);

  // On macOS or Windows, `GeolocationSystemPermissionManager` is never torn
  // down, ensuring its lifetime exceeds that of `this` object. Hence, it is
  // safe to remove the `DanglingUntriaged` annotation.
  const raw_ptr<GeolocationSystemPermissionManager>
      geolocation_system_permission_manager_;

  const scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  const std::string api_key_;

  bool enable_high_accuracy_ = false;
  bool is_permission_granted_ = false;
  LocationProvider::LocationProviderUpdateCallback location_update_callback_;
  std::unique_ptr<PositionCache> position_cache_;  // must outlive `providers_`

  // LocationProviders.
  std::unique_ptr<LocationProvider> network_location_provider_;
  std::unique_ptr<LocationProvider> platform_location_provider_;

  // Whether the system provider is the one to use, rather than the network one.
  bool use_platform_provider_ = BUILDFLAG(IS_MAC);
};

#if BUILDFLAG(IS_MAC)
std::unique_ptr<LocationProvider> NewSystemLocationProvider(
    SystemGeolocationSource& system_geolocation_source);
#endif

}  // namespace device

#endif  // SERVICES_DEVICE_GEOLOCATION_LOCATION_PROVIDER_MANAGER_H_
