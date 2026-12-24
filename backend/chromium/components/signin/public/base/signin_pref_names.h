// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SIGNIN_PUBLIC_BASE_SIGNIN_PREF_NAMES_H_
#define COMPONENTS_SIGNIN_PUBLIC_BASE_SIGNIN_PREF_NAMES_H_

#include "base/component_export.h"
#include "build/build_config.h"
#include "build/buildflag.h"

namespace prefs {

COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kGoogleServicesAccountId[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kGoogleServicesLastSyncingUsername[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kGoogleServicesLastSignedInUsername[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kGoogleServicesUsernamePattern[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kSigninAllowed[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kGaiaCookieLastListAccountsBinaryData[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kSigninAllowedOnNextStartup[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kProfileSeparationSettings[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kProfileSeparationDataMigrationSettings[];
COMPONENT_EXPORT(SIGNIN_SWITCHES)
extern const char kProfileSeparationDomainExceptionList[];

}  // namespace prefs

#endif  // COMPONENTS_SIGNIN_PUBLIC_BASE_SIGNIN_PREF_NAMES_H_
