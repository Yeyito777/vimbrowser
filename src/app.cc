#include "app.h"

#include <string>
#include <utility>

#include "browser_window.h"
#include "include/cef_command_line.h"

namespace vimbrowser {

App::App(WindowSession session, bool disable_gpu, bool sandbox,
         std::string warning)
    : session_(std::make_unique<WindowSession>(std::move(session))),
      disable_gpu_(disable_gpu),
      sandbox_(sandbox),
      warning_(std::move(warning)),
      a26_shell_(session_->a26_shell) {}

void App::OnBeforeCommandLineProcessing(
    const CefString &process_type, CefRefPtr<CefCommandLine> command_line) {
  // Keep shell flags out of Chromium and process-singleton relaunch messages.
  command_line->RemoveSwitch("profile-dir");
  command_line->RemoveSwitch("cache-path");
  command_line->RemoveSwitch("a26-shell");

  command_line->AppendSwitch("disable-background-networking");
  command_line->AppendSwitch("disable-sync");
  command_line->AppendSwitch("no-default-browser-check");
  if (process_type.empty()) {
    // Resolve shell defaults once. Children inherit the browser's full list,
    // including flags supplied by the user and CEF.
    auto disabled = command_line->GetSwitchValue("disable-features").ToString();
    if (!disabled.empty()) {
      disabled += ',';
    }
    disabled += "Translate,MediaRouter";
    if (sandbox_) {
      // Chromium's answer to a network process that fails to start twice.
      disabled += ",RestartNetworkServiceUnsandboxedForFailedLaunch";
    }
    command_line->RemoveSwitch("disable-features");
    command_line->AppendSwitchWithValue("disable-features", disabled);
  }
  if (!command_line->HasSwitch("autoplay-policy")) {
    // Restored tabs still require a user gesture to start playing media.
    command_line->AppendSwitchWithValue("autoplay-policy",
                                        "user-gesture-required");
  }
  if (disable_gpu_) {
    command_line->AppendSwitch("disable-gpu");
  }
  if (a26_shell_) {
    command_line->AppendSwitchWithValue("ozone-platform", "x11");
    command_line->AppendSwitch("disable-dev-shm-usage");
  }
}

bool App::OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine>,
                                      const CefString &) {
  // A durable --profile-dir is intentionally single-writer. For now,
  // acknowledge relaunches so CEF exits the second process cleanly instead of
  // creating a default Chrome-styled window against our profile. Opening URLs
  // in the existing vimbrowser process should go through our Unix IPC protocol.
  return true;
}

void App::OnContextInitialized() {
  CefRefPtr<BrowserWindow> window(new BrowserWindow(std::move(*session_)));
  session_.reset();
  window->Create();
  if (!warning_.empty()) {
    window->SetStatusOutput(warning_, 0);
  }
}

} // namespace vimbrowser
