// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_ALLOW_DISCOURAGED_TYPE_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_ALLOW_DISCOURAGED_TYPE_H_

// This only talks to Chromium's Clang plugin, which we never build with. As an
// annotation on a field it would keep the optimizer from looking through it:
// see partition_alloc/pointers/raw_ptr_exclusion.h.
#define ALLOW_DISCOURAGED_TYPE(reason)

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_ALLOW_DISCOURAGED_TYPE_H_
