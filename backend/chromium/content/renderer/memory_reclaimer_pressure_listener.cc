// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/renderer/memory_reclaimer_pressure_listener.h"

#include <stdlib.h>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#include "partition_alloc/memory_reclaimer.h"

namespace content {

MemoryReclaimerPressureListener::MemoryReclaimerPressureListener()
    : memory_pressure_listener_registration_(
          FROM_HERE,
          base::MemoryPressureListenerTag::kMemoryReclaimerPressureListener,
          this) {}

MemoryReclaimerPressureListener::~MemoryReclaimerPressureListener() = default;

void MemoryReclaimerPressureListener::OnMemoryPressure(
    base::MemoryPressureLevel level) {
  if (level == base::MEMORY_PRESSURE_LEVEL_NONE) {
    return;
  }

  ::partition_alloc::MemoryReclaimer::Instance()->ReclaimAll();

#if defined(__GLIBC__)
  // malloc() is glibc's. It keeps the pages of freed blocks unless they are at
  // the end of the heap: 1 to 13 MB in a background tab after its purge. The
  // garbage collections that this pressure starts free blocks a little later,
  // when they sweep. Critical is what MemoryPurgeManager sends a minute or more
  // after a renderer went into the background.
  if (level == base::MEMORY_PRESSURE_LEVEL_CRITICAL) {
    trim_timer_.Start(FROM_HERE, base::Seconds(5),
                      base::BindOnce([] { malloc_trim(/*pad=*/0); }));
  }
#endif
}

}  // namespace content
