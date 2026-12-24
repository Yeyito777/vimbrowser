#pragma once

// An engine built with vimbrowser_x64_v3 stops with an illegal instruction on a
// CPU without AVX2, and its static initializers run before main(). Functions in
// .preinit_array run before those. Include this once per executable.
#if defined(__linux__) && defined(__x86_64__)

#include <dlfcn.h>
#include <unistd.h>

namespace {

void CheckEngineCpu() {
  // Only an engine built that way has this symbol. Look it up at run time: the
  // package can replace libcef.so without linking this program again.
  if (!dlsym(RTLD_DEFAULT, "vimbrowser_needs_x86_64_v3")) {
    return;
  }
  __builtin_cpu_init();
  if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("bmi2") &&
      __builtin_cpu_supports("fma")) {
    return;
  }
  constexpr char kMessage[] =
      "vimbrowser: this build needs a CPU with AVX2 (x86-64-v3: Intel Haswell, "
      "AMD Excavator or newer).\nBuild the engine without VIMBROWSER_X64_V3 to "
      "run it here.\n";
  [[maybe_unused]] const ssize_t written =
      write(STDERR_FILENO, kMessage, sizeof(kMessage) - 1);
  _exit(1);
}

__attribute__((section(".preinit_array"), used, retain)) void (
    *const g_check_engine_cpu)() = CheckEngineCpu;

}  // namespace

#endif
