#include "app.h"

#include <string>
#include <utility>

#include "browser_window.h"

namespace vimbrowser {

App::App(WindowSession session, bool disable_gpu)
    : session_(std::make_unique<WindowSession>(std::move(session))),
      disable_gpu_(disable_gpu),
      a26_shell_(session_->a26_shell) {}

void App::OnBeforeCommandLineProcessing(
    const CefString &process_type, CefRefPtr<CefCommandLine> command_line) {
  // These are public vimbrowser-level flags. Do not forward them into
  // Chromium's command line or process-singleton relaunch messages.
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
    command_line->RemoveSwitch("disable-features");
    command_line->AppendSwitchWithValue("disable-features",
                                        disabled + "Translate,MediaRouter");
  }
  if (!command_line->HasSwitch("autoplay-policy")) {
    // Desktop Chromium's default is no-user-gesture-required. vimbrowser should
    // not let restored tabs or freshly loaded pages start media on their own;
    // explicit user play/click gestures still work.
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
}

} // namespace vimbrowser
