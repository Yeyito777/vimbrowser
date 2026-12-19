// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <memory>

#include "chrome/browser/page_image_service/image_service_factory.h"

#include "components/page_image_service/image_service.h"

namespace page_image_service {

// static
ImageService* ImageServiceFactory::GetForBrowserContext(
    content::BrowserContext* browser_context) {
  return static_cast<ImageService*>(
      GetInstance().GetServiceForBrowserContext(browser_context, true));
}

// static
ImageServiceFactory& ImageServiceFactory::GetInstance() {
  static base::NoDestructor<ImageServiceFactory> instance;
  return *instance;
}

ImageServiceFactory::ImageServiceFactory()
    : ProfileKeyedServiceFactory(
          "ImageService",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOriginalOnly)
              // TODO(crbug.com/40257657): Check if this service is needed in
              // Guest mode.
              .WithGuest(ProfileSelection::kOriginalOnly)
              // TODO(crbug.com/41488885): Check if this service is needed for
              // Ash Internals.
              .WithAshInternals(ProfileSelection::kOriginalOnly)
              .Build()) {
}

ImageServiceFactory::~ImageServiceFactory() = default;

std::unique_ptr<KeyedService>
ImageServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  // vimbrowser: no page image service (it needs optimization guide and
  // Google suggest image lookups).
  return nullptr;
}

// static
void ImageServiceFactory::EnsureFactoryBuilt() {
  GetInstance();
}

}  // namespace page_image_service
