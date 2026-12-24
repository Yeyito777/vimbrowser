// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/dns/public/scoped_res_state.h"

#include <cstring>
#include <memory>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "build/build_config.h"

namespace net {

ScopedResState::ScopedResState() {
  UNSAFE_TODO(memset(&res_, 0, sizeof(res_)));
  res_init_result_ = res_ninit(&res_);
}

ScopedResState::~ScopedResState() {

  // Prefer res_ndestroy where available.
#if BUILDFLAG(IS_APPLE)
  res_ndestroy(&res_);
#else
  res_nclose(&res_);
#endif  // BUILDFLAG(IS_APPLE) || BUILDFLAG(IS_FREEBSD)

}

bool ScopedResState::IsValid() const {
  return res_init_result_ == 0;
}

const struct __res_state& ScopedResState::state() const {
  DCHECK(IsValid());
  return res_;
}

}  // namespace net
