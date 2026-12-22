// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PREF_REGISTRY_PREF_REGISTRY_SYNCABLE_H_
#define COMPONENTS_PREF_REGISTRY_PREF_REGISTRY_SYNCABLE_H_

#include <stdint.h>

#include <string_view>

#include "base/component_export.h"
#include "components/prefs/pref_registry_simple.h"

// TODO(tfarina): Change this namespace to pref_registry.
namespace user_prefs {

// Registration flags used by existing profile preference declarations.
// Account value precedence is defined by the syncable preference database.
class COMPONENT_EXPORT(COMPONENTS_PREF_REGISTRY) PrefRegistrySyncable
    : public PrefRegistrySimple {
 public:
  // Enum of flags used when registering preferences to determine if it should
  // be synced or not. These flags are mutually exclusive, only one of them
  // should ever be specified.
  //
  // Note: These must NOT overlap with PrefRegistry::PrefRegistrationFlags.
  //
  // Note: If adding a new pref with these flags, add the same to the syncable
  // prefs database as well. Refer to components/sync_preferences/README.md for
  // more details about syncable prefs, and chrome/browser/prefs/README.md for
  // details about prefs in general.
  enum PrefRegistrationFlags : uint32_t {
    // The pref will be synced.
    SYNCABLE_PREF = 1 << 0,

    // The pref will be synced. The pref will never be encrypted and will be
    // synced before other datatypes.
    // Because they're never encrypted:
    // -- they can be synced down on first sync before the user is prompted for
    //    a passphrase.
    // -- they are preferred for receiving server-provided data.
    SYNCABLE_PRIORITY_PREF = 1 << 1,

  };

  PrefRegistrySyncable();

  PrefRegistrySyncable(const PrefRegistrySyncable&) = delete;
  PrefRegistrySyncable& operator=(const PrefRegistrySyncable&) = delete;

 private:
  ~PrefRegistrySyncable() override;

  // PrefRegistrySimple overrides.
  void OnPrefRegistered(std::string_view path, uint32_t flags) override;
};

}  // namespace user_prefs

#endif  // COMPONENTS_PREF_REGISTRY_PREF_REGISTRY_SYNCABLE_H_
