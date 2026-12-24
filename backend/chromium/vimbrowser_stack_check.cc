// Copyright 2026 The vimbrowser Authors. All rights reserved.

#include <algorithm>
#include <cstdio>
#include <thread>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/debug/stack_trace.h"

namespace {

constexpr int kDepth = 12;

// Check the actual call site, since extra frames from the runtime could
// otherwise mask lost frames in optimized builds.
NOINLINE DISABLE_TAIL_CALLS void Descend(int remaining) {
  if (remaining) {
    Descend(remaining - 1);
    return;
  }
  const base::debug::StackTrace trace;
  const void* caller = __builtin_return_address(0);
  CHECK(std::ranges::count(trace.addresses(), caller) == kDepth);
}

}  // namespace

int main() {
  Descend(kDepth);
  std::thread(Descend, kDepth).join();
  std::puts("PASS native stack frames on main and worker threads");
}
