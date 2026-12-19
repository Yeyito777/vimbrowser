// Entry point for the vimbrowser Helper apps (renderer / GPU / plugin /
// alerts subprocesses) on macOS. Linux runs subprocesses through the main
// executable, but macOS requires distinct helper app bundles.
//
// Share the renderer callbacks with Linux without loading a browser session.
#include "app.h"
#include "include/cef_app.h"
#include "include/wrapper/cef_library_loader.h"

int main(int argc, char* argv[]) {
  CefScopedLibraryLoader library_loader;
  if (!library_loader.LoadInHelper()) {
    return 1;
  }

  CefMainArgs main_args(argc, argv);
  CefRefPtr<vimbrowser::App> app(new vimbrowser::App());
  return CefExecuteProcess(main_args, app, nullptr);
}
