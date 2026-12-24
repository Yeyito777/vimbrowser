// Child processes use the browser's resolved command line. They need no
// application callbacks, views, profile initialization or download code.
#if defined(__linux__)
#include <X11/Xlib.h>
#elif defined(__APPLE__)
#include "include/cef_sandbox_mac.h"
#include "include/wrapper/cef_library_loader.h"
#endif

#include <cstdio>
#include <cstring>

#include "include/capi/cef_app_capi.h"
#include "include/cef_api_hash.h"

#include "cpu_check.h"

#if defined(__linux__)
// The zygote changes the stack canary across fork. Only this small entry
// point can return with a different canary after cef_execute_process.
__attribute__((no_stack_protector))
#endif
int main(int argc, char* argv[]) {
#if defined(__APPLE__)
  // The browser names the pipe with this process's policy when it wants it
  // confined. Enter the sandbox before loading the framework, or not at all.
  CefScopedSandboxContext sandbox;
  for (int i = 1; i < argc; ++i) {
    constexpr char kSeatbeltClient[] = "--seatbelt-client=";
    if (!std::strncmp(argv[i], kSeatbeltClient, sizeof(kSeatbeltClient) - 1)) {
      if (!sandbox.Initialize(argc, argv)) {
        std::fputs("vimbrowser: cannot enter the sandbox\n", stderr);
        return 1;
      }
      break;
    }
  }

  CefScopedLibraryLoader library_loader;
  if (!library_loader.LoadInHelper()) {
    return 1;
  }
#else
  XInitThreads();
#endif

  // Match CefExecuteProcess's ABI check before using CEF's C entry point.
  const char* hash = cef_api_hash(CEF_API_VERSION, 0);
  if (!hash || std::strcmp(hash, CEF_API_HASH_PLATFORM)) {
    std::fputs("vimbrowser: incompatible CEF helper and framework\n", stderr);
    return 1;
  }
  const cef_main_args_t args{argc, argv};
  return cef_execute_process(&args, nullptr, nullptr);
}
