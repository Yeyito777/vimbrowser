// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/pref_registry/pref_registry_syncable.h"

#include <string_view>

#include "base/check.h"

namespace user_prefs {

PrefRegistrySyncable::PrefRegistrySyncable() = default;

PrefRegistrySyncable::~PrefRegistrySyncable() = default;

void PrefRegistrySyncable::OnPrefRegistered(std::string_view path,
                                            uint32_t flags) {
  // Tests that |flags| does not contain both SYNCABLE_PREF and
  // SYNCABLE_PRIORITY_PREF flags at the same time.
  DCHECK(!(flags & PrefRegistrySyncable::SYNCABLE_PREF) ||
         !(flags & PrefRegistrySyncable::SYNCABLE_PRIORITY_PREF));
}

}  // namespace user_prefs
