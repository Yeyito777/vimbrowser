// Copyright 2020 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_COMMON_APP_MANAGER_H_
#define CEF_LIBCEF_COMMON_APP_MANAGER_H_
#pragma once

#include "build/build_config.h"
#include "cef/include/cef_app.h"
#include "cef/include/cef_request_context.h"
#include "content/public/common/content_client.h"

// Exposes global application state in the main and render processes.
class CefAppManager {
 public:
  CefAppManager(const CefAppManager&) = delete;
  CefAppManager& operator=(const CefAppManager&) = delete;

  // Returns the singleton instance that is scoped to CEF lifespan.
  static CefAppManager* Get();

  // The following methods are available in both processes.

  virtual CefRefPtr<CefApp> GetApplication() = 0;
  virtual content::ContentClient* GetContentClient() = 0;

  // The following methods are only available in the main (browser) process.

  virtual CefRefPtr<CefRequestContext> GetGlobalRequestContext() = 0;

 protected:
  CefAppManager();
  virtual ~CefAppManager();
};

#endif  // CEF_LIBCEF_COMMON_APP_MANAGER_H_
