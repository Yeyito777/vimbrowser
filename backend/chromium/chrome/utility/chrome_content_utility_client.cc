// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/utility/chrome_content_utility_client.h"

#include "chrome/utility/services.h"

ChromeContentUtilityClient::ChromeContentUtilityClient() = default;

ChromeContentUtilityClient::~ChromeContentUtilityClient() = default;

void ChromeContentUtilityClient::RegisterMainThreadServices(
    mojo::ServiceFactory& services) {
  if (utility_process_running_elevated_)
    return ::RegisterElevatedMainThreadServices(services);
  return ::RegisterMainThreadServices(services);
}

void ChromeContentUtilityClient::RegisterIOThreadServices(
    mojo::ServiceFactory& services) {
  return ::RegisterIOThreadServices(services);
}
