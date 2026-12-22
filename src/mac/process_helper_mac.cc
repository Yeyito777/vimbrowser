// All CEF helper bundles on macOS run this same entry point.
#include "include/wrapper/cef_library_loader.h"
#include "subprocess_app.h"

int main(int argc, char* argv[]) {
  CefScopedLibraryLoader library_loader;
  if (!library_loader.LoadInHelper()) {
    return 1;
  }

  CefMainArgs main_args(argc, argv);
  return CefExecuteProcess(main_args, new vimbrowser::SubprocessApp(), nullptr);
}
