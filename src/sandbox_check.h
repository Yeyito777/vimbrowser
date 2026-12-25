#pragma once

// Web content runs in Chromium's sandbox by default on Linux x64, and with
// VIMBROWSER_SANDBOX=1 elsewhere; 0 turns it off. On Linux Chromium ends without
// user namespaces and goes on without some other parts, so check first what the
// kernel can do. If something is missing, a sandbox that was asked for is an
// error, and the default gives way and the window says so. With other
// GPUs than AMD's the GPU process can still end up without its filter, see
// docs/engine.md.

#include <cstdlib>
#include <string>
#include <string_view>

#if defined(__linux__)
#include <linux/seccomp.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#elif defined(__APPLE__)
#include <unistd.h>

// From libSystem, without a public header. Chromium uses it the same way.
extern "C" int sandbox_check(pid_t pid, const char* operation, int type, ...);
#endif

namespace vimbrowser {

struct SandboxChoice {
  bool enabled = false;
  std::string error;    // Why the browser cannot start as asked.
  std::string warning;  // Why it starts without the default sandbox.
};

// The Linux arm64 build is the A26 phone's, which runs as root without a zygote.
#if defined(__linux__) && defined(__x86_64__)
inline constexpr bool kSandboxByDefault = true;
#else
inline constexpr bool kSandboxByDefault = false;
#endif

#if defined(__linux__)
// Runs in a child process, as it changes the caller. Returns errno or 0.
inline int TryNamespaces(int types) {
  const pid_t child = fork();
  if (child < 0) {
    return errno;
  }
  if (child == 0) {
    // The user namespace comes first and gives the rights to create the others.
    if (unshare(CLONE_NEWUSER) != 0 || (types && unshare(types) != 0)) {
      _exit(errno);
    }
    _exit(0);
  }
  int status = 0;
  while (waitpid(child, &status, 0) < 0) {
    if (errno != EINTR) {
      return errno;
    }
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : ECHILD;
}

inline std::string MissingSandboxSupport() {
  if (geteuid() == 0) {
    return "Chromium's sandbox does not work as root";
  }
  if (const int error = TryNamespaces(0)) {
    return std::string("this kernel refuses unprivileged user namespaces (") +
           std::strerror(error) +
           "; see the sysctls kernel.unprivileged_userns_clone, "
           "user.max_user_namespaces and "
           "kernel.apparmor_restrict_unprivileged_userns)";
  }
  if (const int error = TryNamespaces(CLONE_NEWPID | CLONE_NEWNET)) {
    return std::string("this kernel refuses process and network namespaces "
                       "inside a user namespace (") +
           std::strerror(error) +
           "; AppArmor's kernel.apparmor_restrict_unprivileged_userns does that)";
  }
  // A null filter is refused with EFAULT if, and only if, filters are supported.
  if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, nullptr) != -1 ||
      errno != EFAULT ||
      syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC,
              nullptr) != -1 ||
      errno != EFAULT) {
    return "this kernel has no system call filters (CONFIG_SECCOMP_FILTER)";
  }
  return {};
}
#elif defined(__APPLE__)
// Every macOS has the sandbox. The helpers enter it with a library of the
// framework, and end if they can't.
inline std::string MissingSandboxSupport(const std::string& exe_dir) {
  if (sandbox_check(getpid(), nullptr, 0) != 0) {
    return "the browser runs inside another sandbox already";
  }
  const std::string library =
      exe_dir + "/../Frameworks/Chromium Embedded Framework.framework/"
                "Libraries/libcef_sandbox.dylib";
  if (access(library.c_str(), R_OK) != 0) {
    return "cannot read " + library;
  }
  return {};
}
#endif

// `exe_dir` is the directory of the browser's own executable.
inline SandboxChoice ChooseSandbox([[maybe_unused]] int argc,
                                   [[maybe_unused]] char* const argv[],
                                   [[maybe_unused]] const std::string& exe_dir) {
  const char* const wish = std::getenv("VIMBROWSER_SANDBOX");
  const std::string_view value = wish ? wish : "";
  if (value == "0" || (value.empty() && !kSandboxByDefault)) {
    return {};
  }
  if (!value.empty() && value != "1") {
    return {false, "VIMBROWSER_SANDBOX must be 0 or 1", {}};
  }
#if defined(__linux__) || defined(__APPLE__)
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--") {
      break;
    }
    // Chromium also accepts one dash, and a value on any switch.
    const std::string_view name =
        arg.substr(0, arg.find('=')).substr(arg.starts_with("--") ? 2 : 1);
    for (const std::string_view off :
         {"no-sandbox", "no-zygote", "no-zygote-sandbox", "disable-gpu-sandbox",
          "disable-namespace-sandbox", "disable-seccomp-filter-sandbox",
          "single-process", "in-process-gpu"}) {
      if (arg.starts_with('-') && name == off) {
        return {false,
                "--" + std::string(off) +
                    " contradicts the sandbox; VIMBROWSER_SANDBOX=0 turns it off",
                {}};
      }
    }
  }
#if defined(__linux__)
  const std::string missing = MissingSandboxSupport();
#else
  const std::string missing = MissingSandboxSupport(exe_dir);
#endif
  if (!missing.empty()) {
    if (value.empty()) {
      return {false, {}, "running without the sandbox: " + missing};
    }
    return {false, "VIMBROWSER_SANDBOX=1: " + missing, {}};
  }
  return {true, {}, {}};
#else
  return {false, "VIMBROWSER_SANDBOX=1 works on Linux and macOS only", {}};
#endif
}

}  // namespace vimbrowser
