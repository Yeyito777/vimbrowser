// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/loader/fetch/code_cache_host.h"

#include <utility>

#include "base/check.h"

namespace blink {

CodeCacheHost::CodeCacheHost(mojo::Remote<mojom::blink::CodeCacheHost> remote)
    : remote_(std::move(remote)) {
  DCHECK(remote_.is_bound());
}

CodeCacheHost::~CodeCacheHost() = default;

base::WeakPtr<CodeCacheHost> CodeCacheHost::GetWeakPtr() {
  DCHECK(remote_.is_bound());
  return weak_factory_.GetWeakPtr();
}

}  // namespace blink
