// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/content_settings/core/browser/user_modifiable_provider.h"

#include "base/functional/callback.h"

namespace content_settings {

void UserModifiableProvider::EnsureUpdatedSettings(base::OnceClosure callback) {
  std::move(callback).Run();
}

}  // namespace content_settings
