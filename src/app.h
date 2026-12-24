#pragma once

#include <memory>
#include <string>

#include "config.h"
#include "include/cef_app.h"
#include "include/cef_browser_process_handler.h"

namespace vimbrowser {

class App final : public CefApp, public CefBrowserProcessHandler {
public:
  // The window shows `warning` until its next message.
  App(WindowSession session, bool disable_gpu, bool sandbox, std::string warning);

  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override {
    return this;
  }

  void OnBeforeCommandLineProcessing(
      const CefString &process_type,
      CefRefPtr<CefCommandLine> command_line) override;
  bool OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine> command_line,
                                   const CefString &current_directory) override;
  void OnContextInitialized() override;

private:
  std::unique_ptr<WindowSession> session_;
  const bool disable_gpu_;
  const bool sandbox_;
  const std::string warning_;
  const bool a26_shell_;

  IMPLEMENT_REFCOUNTING(App);
  DISALLOW_COPY_AND_ASSIGN(App);
};

} // namespace vimbrowser
