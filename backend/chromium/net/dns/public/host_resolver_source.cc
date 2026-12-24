// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/dns/public/host_resolver_source.h"

#include <optional>

#include "base/values.h"

namespace net {

base::Value ToValue(HostResolverSource source) {
  return base::Value(static_cast<int>(source));
}

}  // namespace net
