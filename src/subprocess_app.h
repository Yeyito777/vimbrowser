#pragma once

#include "include/cef_app.h"
#include "include/cef_command_line.h"

namespace vimbrowser {

// Browser and subprocesses use the same command-line policy. Keep it independent
// of windows and profiles so the Mac helpers can link just the CEF wrapper.
inline void ConfigureProcessCommandLine(
    const CefString &process_type, const CefRefPtr<CefCommandLine> &command_line) {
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
    command_line->RemoveSwitch("disable-features");
    command_line->AppendSwitchWithValue("disable-features",
                                        disabled + "Translate,MediaRouter");
  }
  if (!command_line->HasSwitch("autoplay-policy")) {
    // Restored tabs still require a user gesture to start playing media.
    command_line->AppendSwitchWithValue("autoplay-policy",
                                        "user-gesture-required");
  }
}

class SubprocessApp final : public CefApp {
public:
  SubprocessApp() = default;

  void OnBeforeCommandLineProcessing(
      const CefString &process_type,
      CefRefPtr<CefCommandLine> command_line) override {
    ConfigureProcessCommandLine(process_type, command_line);
  }

private:
  IMPLEMENT_REFCOUNTING(SubprocessApp);
  DISALLOW_COPY_AND_ASSIGN(SubprocessApp);
};

} // namespace vimbrowser
